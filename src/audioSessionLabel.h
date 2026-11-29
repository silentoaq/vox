#pragma once
#include <windows.h>
#include <wrl.h>

#include <thread>

class AudioSessionLabel {
public:
  AudioSessionLabel();
  ~AudioSessionLabel();
  AudioSessionLabel(const AudioSessionLabel&) = delete;
  AudioSessionLabel& operator=(const AudioSessionLabel&) = delete;

  void follow(DWORD browserProcessId);

private:
  class Watcher;
  Microsoft::WRL::ComPtr<Watcher> watcher_;
  std::thread thread_;
};
