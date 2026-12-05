#include "vbcable.h"

#include <objbase.h>
#include <shellapi.h>

#include <filesystem>

#include "files.h"
#include "http.h"
#include "sha256.h"
#include "text.h"

namespace {

constexpr wchar_t kPackageUrl[] = L"https://download.vb-audio.com/Download_CABLE/VBCABLE_Driver_Pack46.zip";
constexpr char kPackageSha256[] = "bc44e8974191a5a2427d6c979e2dab08dbb09925f3f435dfa2f0ba3e45b6eb90";
constexpr wchar_t kPackageFile[] = L"\\VBCABLE_Driver_Pack46.zip";
constexpr wchar_t kSetupFile[] = L"\\VBCABLE_Setup_x64.exe";

}

VbCableResult installVbCable(HWND owner) {
  const std::wstring dir = appDataDir() + L"\\vbcable";
  std::filesystem::remove_all(dir);
  std::filesystem::create_directories(dir);
  const std::wstring archive = dir + kPackageFile;
  const std::wstring setup = dir + kSetupFile;

  VbCableResult result;
  std::wstring error = httpDownload(kPackageUrl, archive);
  if (!error.empty()) result.error = tr(Text::VbCableDownload, {error});
  else if (fileSha256(archive) != kPackageSha256) result.error = tr(Text::VbCableMismatch);
  else if (!(error = unzip(archive, dir)).empty()) result.error = error;
  else {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    SHELLEXECUTEINFOW info{sizeof info};
    info.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC;
    info.hwnd = owner;
    info.lpVerb = L"runas";
    info.lpFile = setup.c_str();
    info.lpDirectory = dir.c_str();
    info.nShow = SW_SHOWNORMAL;
    if (ShellExecuteExW(&info)) {
      WaitForSingleObject(info.hProcess, INFINITE);
      CloseHandle(info.hProcess);
    } else {
      DWORD code = GetLastError();
      if (code == ERROR_CANCELLED) result.cancelled = true;
      else result.error = tr(Text::VbCableStart, {std::to_wstring(code)});
    }
    CoUninitialize();
  }
  std::filesystem::remove_all(dir);
  return result;
}
