#include "sha256.h"

namespace {

constexpr DWORD kHashChunk = 1 << 20;

}

std::optional<std::string> fileSha256(const std::wstring& path) {
  HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
  if (file == INVALID_HANDLE_VALUE) return std::nullopt;
  Sha256 hash;
  std::vector<char> buffer(kHashChunk);
  DWORD read = 0;
  bool ok = true;
  while ((ok = ReadFile(file, buffer.data(), kHashChunk, &read, nullptr)) && read > 0) hash.add(buffer.data(), read);
  CloseHandle(file);
  if (!ok) return std::nullopt;
  return hash.hex();
}
