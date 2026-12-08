#include <windows.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <tlhelp32.h>

#include <filesystem>
#include <string>
#include <vector>

#include "files.h"
#include "install.h"
#include "log.h"

namespace {

std::wstring errorText(DWORD code) { return L"錯誤碼 " + std::to_wstring(code); }

bool exists(const std::wstring& path) { return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES; }

bool voxRunning() {
  HANDLE mutex = OpenMutexW(SYNCHRONIZE, FALSE, kInstanceMutex);
  if (mutex) {
    CloseHandle(mutex);
    return true;
  }
  return GetLastError() != ERROR_FILE_NOT_FOUND;
}

bool move(const std::wstring& from, const std::wstring& to) {
  if (MoveFileW(from.c_str(), to.c_str())) return true;
  writeLog(L"改名失敗：" + from + L" → " + to + L"，" + errorText(GetLastError()));
  return false;
}

bool removeTree(const std::wstring& path) {
  if (!exists(path)) return true;
  std::error_code error;
  std::filesystem::remove_all(path, error);
  if (!error) return true;
  writeLog(L"刪不掉 " + path + L"，" + errorText(DWORD(error.value())));
  return false;
}

std::vector<DWORD> processesIn(const std::wstring& dir) {
  const std::wstring prefix = dir + L"\\";
  std::vector<DWORD> found;
  HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
  if (snapshot == INVALID_HANDLE_VALUE) {
    writeLog(L"列不出執行中的程式，" + errorText(GetLastError()));
    return found;
  }
  PROCESSENTRY32W entry{sizeof entry};
  for (BOOL more = Process32FirstW(snapshot, &entry); more; more = Process32NextW(snapshot, &entry)) {
    if (entry.th32ProcessID == GetCurrentProcessId()) continue;
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, entry.th32ProcessID);
    if (!process) continue;
    std::wstring path(UNICODE_STRING_MAX_CHARS, L'\0');
    DWORD size = DWORD(path.size());
    if (QueryFullProcessImageNameW(process, 0, path.data(), &size) && size > prefix.size() &&
        CompareStringOrdinal(path.c_str(), int(prefix.size()), prefix.c_str(), int(prefix.size()), TRUE) == CSTR_EQUAL)
      found.push_back(entry.th32ProcessID);
    CloseHandle(process);
  }
  CloseHandle(snapshot);
  return found;
}

void endProcessesIn(const std::wstring& dir) {
  for (DWORD pid : processesIn(dir)) {
    HANDLE process = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, pid);
    if (!process || !TerminateProcess(process, 1)) {
      writeLog(L"結束不了 " + dir + L" 裡的 pid " + std::to_wstring(pid) + L"，" + errorText(GetLastError()));
      if (process) CloseHandle(process);
      continue;
    }
    writeLog(L"結束了 " + dir + L" 裡的 pid " + std::to_wstring(pid));
    WaitForSingleObject(process, INFINITE);
    CloseHandle(process);
  }
}

void settle(const std::wstring& root) {
  const std::wstring current = root + kCurrentDir;
  const std::wstring next = root + kNextDir;
  const std::wstring old = root + kOldDir;
  if (!exists(next) && !exists(old)) return;
  endProcessesIn(current);
  if (!exists(current)) {
    const std::wstring& source = exists(next) ? next : old;
    if (move(source, current)) {
      writeLog(&source == &next ? L"換上新版" : L"新版沒換上，改回原本的版本");
      removeTree(old);
    }
    return;
  }
  if (!removeTree(old) || !exists(next)) return;
  if (!move(current, old)) return;
  if (!move(next, current)) {
    move(old, current);
    return;
  }
  writeLog(L"換上新版");
  removeTree(old);
}

bool settled(const std::wstring& root) {
  HANDLE lock = CreateMutexW(nullptr, FALSE, kApplyMutex);
  if (!lock) {
    writeLog(L"建不了換版用的鎖，" + errorText(GetLastError()));
    return false;
  }
  WaitForSingleObject(lock, INFINITE);
  if (!voxRunning()) settle(root);
  const bool done = exists(root + kCurrentDir) && !exists(root + kNextDir);
  ReleaseMutex(lock);
  CloseHandle(lock);
  return done;
}

int launch(const std::wstring& root) {
  const std::wstring exe = root + kCurrentDir + L"\\" APP_NAME L".exe";
  std::wstring commandLine = L"\"" + exe + L"\"";
  if (const wchar_t* args = PathGetArgsW(GetCommandLineW()); *args) commandLine += L" " + std::wstring(args);
  STARTUPINFOW own{sizeof own};
  GetStartupInfoW(&own);
  STARTUPINFOW startup{sizeof startup};
  startup.dwFlags = own.dwFlags & STARTF_USESHOWWINDOW;
  startup.wShowWindow = own.wShowWindow;
  PROCESS_INFORMATION process{};
  AllowSetForegroundWindow(ASFW_ANY);
  if (!CreateProcessW(exe.c_str(), commandLine.data(), nullptr, nullptr, FALSE, 0, nullptr, root.c_str(), &startup, &process)) {
    writeLog(L"開不了 " + exe + L"，" + errorText(GetLastError()));
    promptReinstall(Text::FilesBroken);
    return 1;
  }
  CloseHandle(process.hThread);
  CloseHandle(process.hProcess);
  return 0;
}

}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  int argc = 0;
  wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
  const std::wstring mode = argc > 1 ? argv[1] : L"";
  const std::wstring target = argc > 2 ? argv[2] : L"";
  LocalFree(argv);

  if (mode == L"--end") {
    if (target.empty()) return 1;
    writeLog(L"安裝程式要結束 " + target + L" 裡卡住的 Vox");
    endProcessesIn(target);
    return 0;
  }
  const std::wstring root = exeDir();
  if (mode == L"--apply") return settled(root) ? 0 : 1;
  settled(root);
  return launch(root);
}
