#include "log.h"

#include <windows.h>

#include "files.h"

void writeLog(const std::wstring& line) {
  SYSTEMTIME now;
  GetLocalTime(&now);
  wchar_t stamp[64];
  swprintf_s(stamp, L"%04u-%02u-%02u %02u:%02u:%02u.%03u pid %lu ", now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute,
             now.wSecond, now.wMilliseconds, GetCurrentProcessId());
  const std::wstring text = stamp + line + L"\r\n";
  int n = WideCharToMultiByte(CP_UTF8, 0, text.data(), int(text.size()), nullptr, 0, nullptr, nullptr);
  std::string bytes(n, '\0');
  WideCharToMultiByte(CP_UTF8, 0, text.data(), int(text.size()), bytes.data(), n, nullptr, nullptr);
  wchar_t name[32];
  swprintf_s(name, L"\\vox-%04u%02u%02u.log", now.wYear, now.wMonth, now.wDay);
  HANDLE file = CreateFileW((appDataDir() + name).c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS,
                            FILE_ATTRIBUTE_NORMAL, nullptr);
  if (file == INVALID_HANDLE_VALUE) {
    OutputDebugStringW((L"紀錄寫不進去：" + text).c_str());
    return;
  }
  DWORD written = 0;
  WriteFile(file, bytes.data(), DWORD(bytes.size()), &written, nullptr);
  CloseHandle(file);
}
