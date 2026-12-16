#include "unelevate.h"

#include <windows.h>
#include <shlwapi.h>
#include <userenv.h>

#include <string>
#include <vector>

#include <winrt/base.h>

#include "files.h"

namespace {

bool elevated(HANDLE token) {
  TOKEN_ELEVATION elevation{};
  DWORD size = 0;
  winrt::check_bool(GetTokenInformation(token, TokenElevation, &elevation, sizeof elevation, &size));
  return elevation.TokenIsElevated != 0;
}

}

bool reopenUnelevated(int show) {
  if (!elevated(GetCurrentProcessToken())) return false;
  DWORD pid = 0;
  GetWindowThreadProcessId(GetShellWindow(), &pid);
  winrt::handle shell(OpenProcess(PROCESS_CREATE_PROCESS | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid));
  winrt::check_bool(bool(shell));
  winrt::handle token;
  winrt::check_bool(OpenProcessToken(shell.get(), TOKEN_QUERY | TOKEN_DUPLICATE, token.put()));
  if (elevated(token.get())) return false;

  SIZE_T size = 0;
  InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
  std::vector<char> buffer(size);
  auto* attributes = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(buffer.data());
  winrt::check_bool(InitializeProcThreadAttributeList(attributes, 1, 0, &size));
  HANDLE parent = shell.get();
  const BOOL attached =
    UpdateProcThreadAttribute(attributes, 0, PROC_THREAD_ATTRIBUTE_PARENT_PROCESS, &parent, sizeof parent, nullptr, nullptr);
  void* environment = nullptr;
  const BOOL built = attached && CreateEnvironmentBlock(&environment, token.get(), FALSE);
  const std::wstring dir = exeDir();
  const std::wstring exe = dir + L"\\" APP_NAME L".exe";
  std::wstring commandLine = L"\"" + exe + L"\"";
  if (const wchar_t* args = PathGetArgsW(GetCommandLineW()); *args) commandLine += L" " + std::wstring(args);
  STARTUPINFOEXW startup{};
  startup.StartupInfo.cb = sizeof startup;
  startup.StartupInfo.dwFlags = STARTF_USESHOWWINDOW;
  startup.StartupInfo.wShowWindow = WORD(show);
  startup.lpAttributeList = attributes;
  PROCESS_INFORMATION process{};
  AllowSetForegroundWindow(ASFW_ANY);
  const BOOL created = built && CreateProcessW(exe.c_str(), commandLine.data(), nullptr, nullptr, FALSE,
                                               EXTENDED_STARTUPINFO_PRESENT | CREATE_UNICODE_ENVIRONMENT, environment,
                                               dir.c_str(), &startup.StartupInfo, &process);
  const DWORD error = GetLastError();
  if (environment) DestroyEnvironmentBlock(environment);
  DeleteProcThreadAttributeList(attributes);
  if (!created) winrt::throw_hresult(HRESULT_FROM_WIN32(error));
  CloseHandle(process.hThread);
  CloseHandle(process.hProcess);
  return true;
}
