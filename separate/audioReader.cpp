#include "audioReader.h"

#include <windows.h>
#include <mfapi.h>
#include <mferror.h>
#include <mftransform.h>
#include <wmcodecdsp.h>
#include <wrl/client.h>

#include <condition_variable>
#include <cstring>
#include <deque>
#include <fstream>
#include <functional>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>

using Microsoft::WRL::ComPtr;

namespace {

constexpr DWORD kChunk = 64 * 1024;
constexpr uint8_t kAudioProfileUnspecified = 0xFE;
constexpr size_t kWaveInfoTail = 12;
constexpr double kHundredNanoseconds = 1e7;

uint16_t be16(const uint8_t* p) { return uint16_t(p[0] << 8 | p[1]); }
uint32_t be32(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
uint64_t be64(const uint8_t* p) { return uint64_t(be32(p)) << 32 | be32(p + 4); }

void check(HRESULT hr, const char* step) {
  if (FAILED(hr)) throw std::runtime_error(std::string(step) + " failed: " + std::to_string(unsigned(hr)));
}

uint64_t segmentBytes(const uint8_t* body) {
  const bool wide = body[0] != 0;
  const uint8_t* p = body + 12 + (wide ? 8 : 4);
  const uint64_t firstOffset = wide ? be64(p) : be32(p);
  p += (wide ? 8 : 4) + 2;
  const unsigned references = be16(p);
  p += 2;
  uint64_t total = firstOffset;
  for (unsigned i = 0; i < references; ++i, p += 12) total += be32(p) & 0x7FFFFFFF;
  return total;
}

class Incoming {
public:
  explicit Incoming(std::wstring savePath) { std::thread(receive, shared_, std::move(savePath)).detach(); }

  bool waitFor(uint64_t end) {
    std::unique_lock guard(shared_->lock);
    shared_->arrived.wait(guard, [&] { return shared_->finished || shared_->data.size() >= end; });
    return shared_->data.size() >= end;
  }

  std::vector<uint8_t> bytes(uint64_t offset, uint64_t size) {
    std::lock_guard guard(shared_->lock);
    const auto from = shared_->data.begin() + std::ptrdiff_t(offset);
    return {from, from + std::ptrdiff_t(size)};
  }

  std::optional<uint64_t> length() {
    std::lock_guard guard(shared_->lock);
    return shared_->length();
  }

private:
  struct Shared {
    std::mutex lock;
    std::condition_variable arrived;
    std::vector<uint8_t> data;
    bool finished = false;

    std::optional<uint64_t> length() const {
      uint64_t offset = 0;
      while (offset + 8 <= data.size()) {
        uint64_t size = be32(&data[offset]);
        const uint8_t* type = &data[offset + 4];
        if (size == 1) {
          if (offset + 16 > data.size()) break;
          size = be64(&data[offset + 8]);
        }
        if (size == 0 || std::memcmp(type, "moof", 4) == 0) break;
        if (std::memcmp(type, "mdat", 4) == 0) return offset + size;
        if (std::memcmp(type, "sidx", 4) == 0) {
          if (offset + size > data.size()) break;
          return offset + size + segmentBytes(&data[offset + 8]);
        }
        offset += size;
      }
      return std::nullopt;
    }
  };

  static void receive(std::shared_ptr<Shared> shared, std::wstring savePath) {
    std::ofstream save;
    const std::wstring partial = savePath + L".part";
    if (!savePath.empty()) save.open(partial, std::ios::binary | std::ios::trunc);
    const HANDLE input = GetStdHandle(STD_INPUT_HANDLE);
    std::vector<uint8_t> buffer(kChunk);
    DWORD read = 0;
    while (ReadFile(input, buffer.data(), kChunk, &read, nullptr) && read > 0) {
      if (save.is_open()) save.write(reinterpret_cast<const char*>(buffer.data()), read);
      std::lock_guard guard(shared->lock);
      shared->data.insert(shared->data.end(), buffer.begin(), buffer.begin() + read);
      shared->arrived.notify_all();
    }
    std::lock_guard guard(shared->lock);
    shared->finished = true;
    if (save.is_open()) {
      save.close();
      if (shared->length() == shared->data.size()) MoveFileExW(partial.c_str(), savePath.c_str(), MOVEFILE_REPLACE_EXISTING);
      else DeleteFileW(partial.c_str());
    }
    shared->arrived.notify_all();
  }

  std::shared_ptr<Shared> shared_ = std::make_shared<Shared>();
};

struct Box {
  uint64_t start;
  uint64_t body;
  uint64_t end;
  char type[5];
};

struct Packet {
  uint64_t offset;
  uint32_t size;
};

std::vector<uint8_t> audioSpecificConfig(const std::vector<uint8_t>& esds) {
  size_t p = 4;
  const auto descriptor = [&](uint8_t tag) {
    if (esds.at(p++) != tag) throw std::runtime_error("unexpected AAC descriptor");
    size_t length = 0;
    for (int i = 0; i < 4; ++i) {
      const uint8_t byte = esds.at(p++);
      length = length << 7 | (byte & 0x7F);
      if (!(byte & 0x80)) break;
    }
    return length;
  };
  descriptor(0x03);
  p += 2;
  const uint8_t flags = esds.at(p++);
  if (flags & 0x80) p += 2;
  if (flags & 0x40) p += 1 + esds.at(p);
  if (flags & 0x20) p += 2;
  descriptor(0x04);
  p += 13;
  const size_t length = descriptor(0x05);
  if (p + length > esds.size()) throw std::runtime_error("truncated AAC configuration");
  return {esds.begin() + std::ptrdiff_t(p), esds.begin() + std::ptrdiff_t(p + length)};
}

class AacDecoder {
public:
  AacDecoder(const std::vector<uint8_t>& config, uint32_t sampleRate, uint32_t channels) : sampleRate_(sampleRate) {
    check(CoCreateInstance(CLSID_CMSAACDecMFT, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&transform_)), "create AAC decoder");
    ComPtr<IMFMediaType> input;
    check(MFCreateMediaType(&input), "create AAC type");
    check(input->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio), "set AAC major type");
    check(input->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_AAC), "set AAC subtype");
    check(input->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, sampleRate), "set AAC sample rate");
    check(input->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, channels), "set AAC channels");
    check(input->SetUINT32(MF_MT_AAC_PAYLOAD_TYPE, 0), "set AAC payload");
    std::vector<uint8_t> userData(kWaveInfoTail);
    userData[2] = kAudioProfileUnspecified;
    userData.insert(userData.end(), config.begin(), config.end());
    check(input->SetBlob(MF_MT_USER_DATA, userData.data(), UINT32(userData.size())), "set AAC configuration");
    check(transform_->SetInputType(0, input.Get(), 0), "set AAC input");
    for (DWORD index = 0;; ++index) {
      ComPtr<IMFMediaType> type;
      check(transform_->GetOutputAvailableType(0, index, &type), "find float output");
      GUID subtype{};
      check(type->GetGUID(MF_MT_SUBTYPE, &subtype), "read output subtype");
      if (subtype != MFAudioFormat_Float) continue;
      check(transform_->SetOutputType(0, type.Get(), 0), "set float output");
      UINT32 outputChannels = 0;
      check(type->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS, &outputChannels), "read output channels");
      if (outputChannels != 1 && outputChannels != 2) throw std::runtime_error("unsupported channel count " + std::to_string(outputChannels));
      channels_ = outputChannels;
      break;
    }
    MFT_OUTPUT_STREAM_INFO info{};
    check(transform_->GetOutputStreamInfo(0, &info), "read output info");
    providesSamples_ = (info.dwFlags & MFT_OUTPUT_STREAM_PROVIDES_SAMPLES) != 0;
    outputBytes_ = info.cbSize;
    check(transform_->ProcessMessage(MFT_MESSAGE_NOTIFY_BEGIN_STREAMING, 0), "begin streaming");
    check(transform_->ProcessMessage(MFT_MESSAGE_NOTIFY_START_OF_STREAM, 0), "start stream");
  }

  void decode(const std::vector<uint8_t>& packet, const std::function<void(float, float)>& emit) {
    ComPtr<IMFMediaBuffer> buffer;
    check(MFCreateMemoryBuffer(DWORD(packet.size()), &buffer), "create input buffer");
    BYTE* data = nullptr;
    check(buffer->Lock(&data, nullptr, nullptr), "lock input buffer");
    std::memcpy(data, packet.data(), packet.size());
    buffer->Unlock();
    check(buffer->SetCurrentLength(DWORD(packet.size())), "set input length");
    ComPtr<IMFSample> sample;
    check(MFCreateSample(&sample), "create input sample");
    check(sample->AddBuffer(buffer.Get()), "add input buffer");
    check(sample->SetSampleTime(LONGLONG(double(fed_) * kHundredNanoseconds / sampleRate_)), "set input time");
    fed_ += kAacFrame;
    check(transform_->ProcessInput(0, sample.Get(), 0), "decode AAC");
    pull(emit);
  }

  void drain(const std::function<void(float, float)>& emit) {
    check(transform_->ProcessMessage(MFT_MESSAGE_NOTIFY_END_OF_STREAM, 0), "end stream");
    check(transform_->ProcessMessage(MFT_MESSAGE_COMMAND_DRAIN, 0), "drain AAC");
    pull(emit);
  }

private:
  static constexpr uint64_t kAacFrame = 1024;

  void pull(const std::function<void(float, float)>& emit) {
    for (;;) {
      ComPtr<IMFSample> sample;
      if (!providesSamples_) {
        ComPtr<IMFMediaBuffer> buffer;
        check(MFCreateMemoryBuffer(outputBytes_, &buffer), "create output buffer");
        check(MFCreateSample(&sample), "create output sample");
        check(sample->AddBuffer(buffer.Get()), "add output buffer");
      }
      MFT_OUTPUT_DATA_BUFFER output{0, sample.Get(), 0, nullptr};
      DWORD status = 0;
      const HRESULT hr = transform_->ProcessOutput(0, 1, &output, &status);
      if (output.pEvents) output.pEvents->Release();
      if (providesSamples_ && output.pSample) sample.Attach(output.pSample);
      if (hr == MF_E_TRANSFORM_NEED_MORE_INPUT) return;
      check(hr, "read decoded audio");
      ComPtr<IMFMediaBuffer> buffer;
      check(sample->ConvertToContiguousBuffer(&buffer), "contiguous buffer");
      BYTE* data = nullptr;
      DWORD length = 0;
      check(buffer->Lock(&data, nullptr, &length), "lock output buffer");
      const float* samples = reinterpret_cast<const float*>(data);
      const size_t frames = length / (channels_ * sizeof(float));
      for (size_t i = 0; i < frames; ++i) {
        if (channels_ == 2) emit(samples[2 * i], samples[2 * i + 1]);
        else emit(samples[i], samples[i]);
      }
      buffer->Unlock();
    }
  }

  ComPtr<IMFTransform> transform_;
  uint32_t sampleRate_;
  uint32_t channels_ = 0;
  bool providesSamples_ = false;
  DWORD outputBytes_ = 0;
  uint64_t fed_ = 0;
};

class Mp4AacReader final : public AudioReader {
public:
  Mp4AacReader(const std::filesystem::path& savePath, int sampleRate) : incoming_(savePath.wstring()) {
    check(CoInitializeEx(nullptr, COINIT_MULTITHREADED), "initialize COM");
    check(MFStartup(MF_VERSION, MFSTARTUP_LITE), "MFStartup");
    readHeader();
    if (sampleRate_ != uint32_t(sampleRate)) throw std::runtime_error("audio sample rate is " + std::to_string(sampleRate_));
    decoder_.emplace(config_, sampleRate_, channels_);
    if (mediaScale_) estimated_ = int64_t(double(mediaDuration_) * sampleRate / mediaScale_ + 0.5);
  }

  ~Mp4AacReader() override {
    decoder_.reset();
    MFShutdown();
    CoUninitialize();
  }

  int64_t estimatedSamples() const override { return estimated_; }

  bool readMore(Audio& audio) override {
    if (ended_) return false;
    const auto emit = [&](float left, float right) {
      audio.left.push_back(left);
      audio.right.push_back(right);
    };
    if (packets_.empty() && !nextFragment()) {
      decoder_->drain(emit);
      ended_ = true;
      return false;
    }
    const Packet packet = packets_.front();
    packets_.pop_front();
    if (!incoming_.waitFor(packet.offset + packet.size)) throw std::runtime_error("audio ended early");
    decoder_->decode(incoming_.bytes(packet.offset, packet.size), emit);
    return true;
  }

private:
  std::optional<Box> boxAt(uint64_t offset) {
    if (!incoming_.waitFor(offset + 8)) return std::nullopt;
    const auto head = incoming_.bytes(offset, 8);
    uint64_t size = be32(head.data());
    Box box{offset, offset + 8, 0, {}};
    std::memcpy(box.type, head.data() + 4, 4);
    if (size == 1) {
      if (!incoming_.waitFor(offset + 16)) return std::nullopt;
      size = be64(incoming_.bytes(offset + 8, 8).data());
      box.body = offset + 16;
    }
    box.end = size == 0 ? UINT64_MAX : offset + size;
    return box;
  }

  std::vector<uint8_t> body(const Box& box) {
    if (!incoming_.waitFor(box.end)) throw std::runtime_error(std::string("truncated ") + box.type);
    return incoming_.bytes(box.body, box.end - box.body);
  }

  void walk(uint64_t from, uint64_t to, const std::function<void(const Box&)>& visit) {
    for (uint64_t offset = from; offset < to;) {
      auto box = boxAt(offset);
      if (!box) return;
      visit(*box);
      offset = box->end;
    }
  }

  void readSampleEntry(const Box& stsd) {
    const auto content = body(stsd);
    const uint8_t* p = content.data();
    const uint64_t entry = stsd.body + 8;
    if (std::memcmp(p + 12, "mp4a", 4) != 0) throw std::runtime_error("audio is not AAC");
    const uint32_t entrySize = be32(p + 8);
    channels_ = be16(p + 8 + 24);
    sampleRate_ = be32(p + 8 + 32) >> 16;
    walk(entry + 36, entry + entrySize, [&](const Box& child) {
      if (!std::memcmp(child.type, "esds", 4)) config_ = audioSpecificConfig(body(child));
    });
  }

  void readMoov(const Box& moov) {
    walk(moov.body, moov.end, [&](const Box& box) {
      if (!std::memcmp(box.type, "trak", 4)) {
        walk(box.body, box.end, [&](const Box& part) {
          if (!std::memcmp(part.type, "mdia", 4)) {
            walk(part.body, part.end, [&](const Box& media) {
              if (!std::memcmp(media.type, "mdhd", 4)) {
                const auto content = body(media);
                const uint8_t* p = content.data();
                mediaScale_ = be32(p + (p[0] == 1 ? 20 : 12));
                mediaDuration_ = p[0] == 1 ? be64(p + 24) : be32(p + 16);
              } else if (!std::memcmp(media.type, "minf", 4)) {
                walk(media.body, media.end, [&](const Box& stbl) {
                  if (std::memcmp(stbl.type, "stbl", 4)) return;
                  walk(stbl.body, stbl.end, [&](const Box& stsd) {
                    if (!std::memcmp(stsd.type, "stsd", 4)) readSampleEntry(stsd);
                  });
                });
              }
            });
          }
        });
      }
    });
  }

  void readHeader() {
    uint64_t offset = 0;
    for (;;) {
      auto box = boxAt(offset);
      if (!box) throw std::runtime_error("audio ended before the first fragment");
      if (!std::memcmp(box->type, "moov", 4)) readMoov(*box);
      else if (!std::memcmp(box->type, "moof", 4)) break;
      else if (!std::memcmp(box->type, "mdat", 4)) throw std::runtime_error("audio is not fragmented");
      offset = box->end;
    }
    if (config_.empty()) throw std::runtime_error("audio has no AAC configuration");
    total_ = incoming_.length();
    next_ = offset;
  }

  void readTraf(const Box& traf, uint64_t moofStart) {
    uint64_t base = moofStart;
    uint32_t defaultSize = 0;
    walk(traf.body, traf.end, [&](const Box& box) {
      const auto content = body(box);
      const uint8_t* p = content.data();
      const uint32_t flags = be32(p) & 0xFFFFFF;
      if (!std::memcmp(box.type, "tfhd", 4)) {
        const uint8_t* q = p + 8;
        if (flags & 0x1) {
          base = be64(q);
          q += 8;
        }
        if (flags & 0x2) q += 4;
        if (flags & 0x8) q += 4;
        if (flags & 0x10) defaultSize = be32(q);
      } else if (!std::memcmp(box.type, "trun", 4)) {
        const uint32_t count = be32(p + 4);
        const uint8_t* q = p + 8;
        uint64_t offset = base;
        if (flags & 0x1) {
          offset = base + int32_t(be32(q));
          q += 4;
        }
        if (flags & 0x4) q += 4;
        for (uint32_t i = 0; i < count; ++i) {
          if (flags & 0x100) q += 4;
          uint32_t size = defaultSize;
          if (flags & 0x200) {
            size = be32(q);
            q += 4;
          }
          if (flags & 0x400) q += 4;
          if (flags & 0x800) q += 4;
          if (!size) throw std::runtime_error("fragment has no sample sizes");
          packets_.push_back({offset, size});
          offset += size;
        }
      }
    });
  }

  bool nextFragment() {
    for (;;) {
      if (total_ && next_ >= *total_) return false;
      auto box = boxAt(next_);
      if (!box) {
        if (total_) throw std::runtime_error("audio ended early");
        return false;
      }
      next_ = box->end;
      if (!std::memcmp(box->type, "moof", 4)) {
        walk(box->body, box->end, [&](const Box& traf) {
          if (!std::memcmp(traf.type, "traf", 4)) readTraf(traf, box->start);
        });
        if (!packets_.empty()) return true;
      }
      if (box->end == UINT64_MAX) return false;
    }
  }

  Incoming incoming_;
  std::optional<AacDecoder> decoder_;
  std::vector<uint8_t> config_;
  uint32_t sampleRate_ = 0;
  uint32_t channels_ = 0;
  uint32_t mediaScale_ = 0;
  uint64_t mediaDuration_ = 0;
  int64_t estimated_ = 0;
  std::optional<uint64_t> total_;
  uint64_t next_ = 0;
  std::deque<Packet> packets_;
  bool ended_ = false;
};

}

std::unique_ptr<AudioReader> openInputAudio(const std::filesystem::path& savePath, int sampleRate) {
  return std::make_unique<Mp4AacReader>(savePath, sampleRate);
}
