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
#include "text.h"
#include "unelevate.h"
#include "updater.h"
#include "version.h"

namespace {

void reportStuck(const wchar_t* reason, const std::wstring& arg) {
  writeLog(reason);
  if (arg.empty()) promptReinstall(Text::InstanceStuck);
}

void forwardTo(HWND hwnd, const std::wstring& arg) {
  if (IsHungAppWindow(hwnd)) {
    reportStuck(L"另一個 Vox 的視窗沒有回應", arg);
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

bool takeOver(HANDLE mutex, const std::wstring& arg) {
  for (int attempt = 0; attempt < 100; ++attempt) {
    if (HWND hwnd = FindWindowW(kWindowClass, nullptr)) {
      forwardTo(hwnd, arg);
      return false;
    }
    const DWORD waited = WaitForSingleObject(mutex, 100);
    if (waited == WAIT_OBJECT_0 || waited == WAIT_ABANDONED) {
      writeLog(L"另一個 Vox 關好了，由這個接手");
      return true;
    }
  }
  reportStuck(L"另一個 Vox 握著單一實例鎖，但找不到它的視窗", arg);
  return false;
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

  try {
    if (reopenUnelevated(show)) {
      writeLog(L"這個 Vox 的權限比桌面高，改用桌面的權限重開");
      return 0;
    }
  } catch (const winrt::hresult_error& e) {
    const std::wstring message =
      tr(Text::StartFailed, {APP_NAME, tr(Text::StepReopenUnelevated), hexText(static_cast<unsigned long>(e.code().value))});
    writeLog(message);
    MessageBoxW(nullptr, message.c_str(), APP_NAME, MB_ICONERROR);
    return 1;
  }

  HANDLE mutex = CreateMutexW(nullptr, TRUE, kInstanceMutex);
  if (GetLastError() == ERROR_ALREADY_EXISTS) {
    writeLog(L"另一個 Vox 握著單一實例鎖");
    if (!takeOver(mutex, arg)) return 0;
  }

  SetCurrentProcessExplicitAppUserModelID(kAppUserModelId);
  winrt::init_apartment(winrt::apartment_type::single_threaded);
  const auto dir = installedDir();
  if (dir) {
    SetCurrentDirectoryW(dir->c_str());
    repairLinkRegistration(*dir);
    if (arg.empty() && launchStagedUpdate()) return 0;
  }

  HANDLE browser = nullptr;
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
    browser = window.releaseBrowserProcess();
  }
  if (browser) {
    const ULONGLONG started = GetTickCount64();
    WaitForSingleObject(browser, INFINITE);
    CloseHandle(browser);
    writeLog(L"WebView2 結束了，等了 " + std::to_wstring(GetTickCount64() - started) + L" 毫秒");
  }
  writeLog(L"收尾完成");
  if (dir) installStagedUpdate();
  ReleaseMutex(mutex);
  CloseHandle(mutex);
  return 0;
}
