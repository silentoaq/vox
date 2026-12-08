#include <windows.h>
#include <shellapi.h>
#include <shobjidl.h>

#include <string>

#include <winrt/base.h>

#include "files.h"
#include "install.h"
#include "link.h"
#include "log.h"
#include "mainWindow.h"
#include "updater.h"
#include "version.h"

namespace {

HWND findRunningWindow() {
  for (int attempt = 0; attempt < 100; ++attempt) {
    if (HWND hwnd = FindWindowW(kWindowClass, nullptr)) return hwnd;
    Sleep(100);
  }
  return nullptr;
}

void forwardToRunning(const std::wstring& arg) {
  HWND hwnd = findRunningWindow();
  const wchar_t* stuck = !hwnd                   ? L"另一個 Vox 握著單一實例鎖，但找不到它的視窗"
                         : IsHungAppWindow(hwnd) ? L"另一個 Vox 的視窗沒有回應"
                                                 : nullptr;
  if (stuck) {
    writeLog(stuck);
    if (arg.empty()) promptReinstall(Text::InstanceStuck);
    return;
  }
  COPYDATASTRUCT data{};
  if (arg.empty()) {
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    AllowSetForegroundWindow(pid);
    data.dwData = ULONG_PTR(CopyKind::Activate);
  } else {
    data.dwData = ULONG_PTR(CopyKind::Link);
    data.cbData = DWORD(arg.size() * sizeof(wchar_t));
    data.lpData = const_cast<wchar_t*>(arg.data());
  }
  writeLog(L"轉給另一個 Vox");
  const ULONGLONG started = GetTickCount64();
  SendMessageW(hwnd, WM_COPYDATA, 0, reinterpret_cast<LPARAM>(&data));
  writeLog(L"轉好了，花了 " + std::to_wstring(GetTickCount64() - started) + L" 毫秒");
}

}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

  int argc = 0;
  wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
  std::wstring arg = argc > 1 ? argv[1] : L"";
  LocalFree(argv);
  if (isOpenLink(arg)) arg.clear();
  writeLog(L"開啟 " VOX_VERSION_STRING L" " + exeDir() + (arg.empty() ? L"" : L"，連結 " + arg));

  HANDLE mutex = CreateMutexW(nullptr, FALSE, kInstanceMutex);
  if (GetLastError() == ERROR_ALREADY_EXISTS) {
    writeLog(L"另一個 Vox 握著單一實例鎖");
    forwardToRunning(arg);
    return 0;
  }

  SetCurrentProcessExplicitAppUserModelID(kAppUserModelId);
  winrt::init_apartment(winrt::apartment_type::single_threaded);
  const auto dir = installedDir();
  if (dir) {
    SetCurrentDirectoryW(dir->c_str());
    repairLinkRegistration(*dir);
    if (arg.empty() && launchStagedUpdate()) return 0;
  }

  {
    MainWindow window(instance);
    if (!arg.empty()) window.openLink(arg);
    window.show(arg.empty() ? show : SW_SHOWNOACTIVATE);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) {
      TranslateMessage(&msg);
      DispatchMessageW(&msg);
    }
    writeLog(L"主視窗關了");
  }
  writeLog(L"收尾完成");
  if (dir) installStagedUpdate();
  CloseHandle(mutex);
  return 0;
}
