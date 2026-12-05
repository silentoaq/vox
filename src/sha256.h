#pragma once
#include <windows.h>
#include <bcrypt.h>

#include <optional>
#include <string>
#include <vector>

class Sha256 {
public:
  Sha256() {
    BCryptOpenAlgorithmProvider(&algorithm_, BCRYPT_SHA256_ALGORITHM, nullptr, 0);
    BCryptCreateHash(algorithm_, &hash_, nullptr, 0, nullptr, 0, 0);
  }
  ~Sha256() {
    BCryptDestroyHash(hash_);
    BCryptCloseAlgorithmProvider(algorithm_, 0);
  }
  Sha256(const Sha256&) = delete;
  Sha256& operator=(const Sha256&) = delete;
  void add(const void* data, size_t size) { BCryptHashData(hash_, PUCHAR(data), ULONG(size), 0); }
  std::vector<BYTE> digest() {
    std::vector<BYTE> out(32);
    BCryptFinishHash(hash_, out.data(), ULONG(out.size()), 0);
    return out;
  }
  std::string hex() {
    static constexpr char kDigits[] = "0123456789abcdef";
    std::string out;
    for (BYTE b : digest()) {
      out += kDigits[b >> 4];
      out += kDigits[b & 15];
    }
    return out;
  }

private:
  BCRYPT_ALG_HANDLE algorithm_ = nullptr;
  BCRYPT_HASH_HANDLE hash_ = nullptr;
};

std::optional<std::string> fileSha256(const std::wstring& path);
