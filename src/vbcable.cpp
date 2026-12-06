#include "vbcable.h"

#include <mmdeviceapi.h>
#include <objbase.h>
#include <shellapi.h>
#include <wrl/client.h>

#include <filesystem>
#include <vector>

#include "files.h"
#include "http.h"
#include "sha256.h"
#include "text.h"

using Microsoft::WRL::ComPtr;

namespace {

constexpr wchar_t kPackageUrl[] = L"https://download.vb-audio.com/Download_CABLE/VBCABLE_Driver_Pack46.zip";
constexpr char kPackageSha256[] = "bc44e8974191a5a2427d6c979e2dab08dbb09925f3f435dfa2f0ba3e45b6eb90";
constexpr wchar_t kPackageFile[] = L"\\VBCABLE_Driver_Pack46.zip";
constexpr wchar_t kSetupFile[] = L"\\VBCABLE_Setup_x64.exe";
constexpr wchar_t kSilentInstall[] = L"-i -h";
constexpr EDataFlow kFlows[] = {eRender, eCapture};
constexpr ERole kRoles[] = {eConsole, eMultimedia, eCommunications};

MIDL_INTERFACE("f8679f50-850a-41cf-9c72-430f290290c8")
IPolicyConfig : public IUnknown {
 public:
  virtual HRESULT STDMETHODCALLTYPE GetMixFormat() = 0;
  virtual HRESULT STDMETHODCALLTYPE GetDeviceFormat() = 0;
  virtual HRESULT STDMETHODCALLTYPE ResetDeviceFormat() = 0;
  virtual HRESULT STDMETHODCALLTYPE SetDeviceFormat() = 0;
  virtual HRESULT STDMETHODCALLTYPE GetProcessingPeriod() = 0;
  virtual HRESULT STDMETHODCALLTYPE SetProcessingPeriod() = 0;
  virtual HRESULT STDMETHODCALLTYPE GetShareMode() = 0;
  virtual HRESULT STDMETHODCALLTYPE SetShareMode() = 0;
  virtual HRESULT STDMETHODCALLTYPE GetPropertyValue() = 0;
  virtual HRESULT STDMETHODCALLTYPE SetPropertyValue() = 0;
  virtual HRESULT STDMETHODCALLTYPE SetDefaultEndpoint(PCWSTR id, ERole role) = 0;
};

class DECLSPEC_UUID("870af99c-171d-4f9e-af0d-e63df40c2bc9") PolicyConfigClient;

struct DefaultEndpoint {
  ERole role;
  std::wstring id;
};

HRESULT readDefaults(std::vector<DefaultEndpoint>& defaults) {
  ComPtr<IMMDeviceEnumerator> enumerator;
  HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&enumerator));
  if (FAILED(hr)) return hr;
  for (EDataFlow flow : kFlows) {
    for (ERole role : kRoles) {
      ComPtr<IMMDevice> device;
      hr = enumerator->GetDefaultAudioEndpoint(flow, role, &device);
      if (hr == E_NOTFOUND) continue;
      if (FAILED(hr)) return hr;
      LPWSTR id = nullptr;
      if (FAILED(hr = device->GetId(&id))) return hr;
      defaults.push_back({role, id});
      CoTaskMemFree(id);
    }
  }
  return S_OK;
}

HRESULT restoreDefaults(const std::vector<DefaultEndpoint>& defaults) {
  ComPtr<IPolicyConfig> policy;
  HRESULT hr = CoCreateInstance(__uuidof(PolicyConfigClient), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&policy));
  if (FAILED(hr)) return hr;
  for (const DefaultEndpoint& endpoint : defaults) {
    if (FAILED(hr = policy->SetDefaultEndpoint(endpoint.id.c_str(), endpoint.role))) return hr;
  }
  return S_OK;
}

void runSetup(HWND owner, const std::wstring& setup, const std::wstring& dir, VbCableResult& result) {
  std::vector<DefaultEndpoint> defaults;
  HRESULT hr = readDefaults(defaults);
  if (FAILED(hr)) {
    result.error = tr(Text::VbCableDefaultsRead, {hexText(static_cast<unsigned long>(hr))});
    return;
  }
  SHELLEXECUTEINFOW info{sizeof info};
  info.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC;
  info.hwnd = owner;
  info.lpVerb = L"runas";
  info.lpFile = setup.c_str();
  info.lpParameters = kSilentInstall;
  info.lpDirectory = dir.c_str();
  info.nShow = SW_HIDE;
  if (!ShellExecuteExW(&info)) {
    DWORD code = GetLastError();
    if (code == ERROR_CANCELLED) result.cancelled = true;
    else result.error = tr(Text::VbCableStart, {std::to_wstring(code)});
    return;
  }
  WaitForSingleObject(info.hProcess, INFINITE);
  DWORD exitCode = 0;
  GetExitCodeProcess(info.hProcess, &exitCode);
  CloseHandle(info.hProcess);
  if (FAILED(hr = restoreDefaults(defaults)))
    result.error = tr(Text::VbCableDefaultsRestore, {hexText(static_cast<unsigned long>(hr))});
  else if (exitCode != 0)
    result.error = tr(Text::VbCableFailed, {std::to_wstring(exitCode)});
}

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
    runSetup(owner, setup, dir, result);
    CoUninitialize();
  }
  std::filesystem::remove_all(dir);
  return result;
}
