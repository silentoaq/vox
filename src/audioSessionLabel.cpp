#include "audioSessionLabel.h"

#include <audiopolicy.h>
#include <mmdeviceapi.h>
#include <tlhelp32.h>

#include <atomic>
#include <condition_variable>
#include <map>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "resource.h"

using Microsoft::WRL::ClassicCom;
using Microsoft::WRL::ComPtr;
using Microsoft::WRL::Make;
using Microsoft::WRL::RuntimeClass;
using Microsoft::WRL::RuntimeClassFlags;

namespace {

DWORD parentOf(DWORD pid) {
  HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
  if (snapshot == INVALID_HANDLE_VALUE) return 0;
  PROCESSENTRY32W entry{};
  entry.dwSize = sizeof entry;
  DWORD parent = 0;
  for (BOOL more = Process32FirstW(snapshot, &entry); more; more = Process32NextW(snapshot, &entry)) {
    if (entry.th32ProcessID == pid) {
      parent = entry.th32ParentProcessID;
      break;
    }
  }
  CloseHandle(snapshot);
  return parent;
}

std::wstring iconPath() {
  wchar_t path[MAX_PATH];
  GetModuleFileNameW(nullptr, path, MAX_PATH);
  return std::wstring(path) + L",-" + std::to_wstring(IDI_APP);
}

}

class AudioSessionLabel::Watcher
    : public RuntimeClass<RuntimeClassFlags<ClassicCom>, IAudioSessionNotification, IMMNotificationClient> {
public:
  void run() {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    ComPtr<IMMDeviceEnumerator> enumerator;
    if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&enumerator)))) {
      enumerator->RegisterEndpointNotificationCallback(this);
      watchActive(enumerator.Get());
      std::unique_lock lock(mutex_);
      while (true) {
        wake_.wait(lock, [&] { return closed_ || rescan_ || !changed_.empty(); });
        if (closed_) break;
        std::vector<std::wstring> changed = std::exchange(changed_, {});
        const bool rescan = std::exchange(rescan_, false);
        lock.unlock();
        for (const auto& id : changed) watch(enumerator.Get(), id);
        if (rescan)
          for (const auto& [id, manager] : managers_) labelAll(manager.Get());
        lock.lock();
      }
      lock.unlock();
      for (const auto& [id, manager] : managers_) manager->UnregisterSessionNotification(this);
      managers_.clear();
      enumerator->UnregisterEndpointNotificationCallback(this);
      enumerator.Reset();
    }
    CoUninitialize();
  }

  void follow(DWORD browser) {
    browser_ = browser;
    std::lock_guard lock(mutex_);
    rescan_ = true;
    wake_.notify_all();
  }

  void close() {
    std::lock_guard lock(mutex_);
    closed_ = true;
    wake_.notify_all();
  }

  STDMETHODIMP OnSessionCreated(IAudioSessionControl* session) override {
    label(session);
    return S_OK;
  }
  STDMETHODIMP OnDeviceStateChanged(LPCWSTR id, DWORD) override { return changed(id); }
  STDMETHODIMP OnDeviceAdded(LPCWSTR id) override { return changed(id); }
  STDMETHODIMP OnDeviceRemoved(LPCWSTR id) override { return changed(id); }
  STDMETHODIMP OnDefaultDeviceChanged(EDataFlow, ERole, LPCWSTR) override { return S_OK; }
  STDMETHODIMP OnPropertyValueChanged(LPCWSTR, const PROPERTYKEY) override { return S_OK; }

private:
  HRESULT changed(LPCWSTR id) {
    std::lock_guard lock(mutex_);
    changed_.emplace_back(id);
    wake_.notify_all();
    return S_OK;
  }

  void watchActive(IMMDeviceEnumerator* enumerator) {
    ComPtr<IMMDeviceCollection> devices;
    if (FAILED(enumerator->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &devices))) return;
    UINT count = 0;
    devices->GetCount(&count);
    for (UINT i = 0; i < count; ++i) {
      ComPtr<IMMDevice> device;
      LPWSTR id = nullptr;
      if (FAILED(devices->Item(i, &device)) || FAILED(device->GetId(&id))) continue;
      watch(enumerator, id);
      CoTaskMemFree(id);
    }
  }

  ComPtr<IAudioSessionManager2> activeRenderManager(IMMDeviceEnumerator* enumerator, const std::wstring& id) {
    ComPtr<IMMDevice> device;
    ComPtr<IMMEndpoint> endpoint;
    EDataFlow flow{};
    DWORD state = 0;
    ComPtr<IAudioSessionManager2> manager;
    if (FAILED(enumerator->GetDevice(id.c_str(), &device)) || FAILED(device.As(&endpoint)) ||
        FAILED(endpoint->GetDataFlow(&flow)) || flow != eRender || FAILED(device->GetState(&state)) ||
        state != DEVICE_STATE_ACTIVE ||
        FAILED(device->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr,
                                reinterpret_cast<void**>(manager.GetAddressOf()))))
      return nullptr;
    return manager;
  }

  void watch(IMMDeviceEnumerator* enumerator, const std::wstring& id) {
    const auto found = managers_.find(id);
    ComPtr<IAudioSessionManager2> manager = activeRenderManager(enumerator, id);
    if (!manager) {
      if (found != managers_.end()) {
        found->second->UnregisterSessionNotification(this);
        managers_.erase(found);
      }
      return;
    }
    if (found != managers_.end() || FAILED(manager->RegisterSessionNotification(this))) return;
    managers_.emplace(id, manager);
    labelAll(manager.Get());
  }

  void labelAll(IAudioSessionManager2* manager) {
    ComPtr<IAudioSessionEnumerator> sessions;
    if (FAILED(manager->GetSessionEnumerator(&sessions))) return;
    int count = 0;
    sessions->GetCount(&count);
    for (int i = 0; i < count; ++i) {
      ComPtr<IAudioSessionControl> session;
      if (SUCCEEDED(sessions->GetSession(i, &session))) label(session.Get());
    }
  }

  void label(IAudioSessionControl* session) {
    const DWORD browser = browser_;
    if (!browser) return;
    ComPtr<IAudioSessionControl2> control;
    DWORD pid = 0;
    if (FAILED(session->QueryInterface(IID_PPV_ARGS(&control))) || FAILED(control->GetProcessId(&pid))) return;
    if (pid != browser && parentOf(pid) != browser) return;
    control->SetDisplayName(APP_NAME, nullptr);
    control->SetIconPath(icon_.c_str(), nullptr);
  }

  const std::wstring icon_ = iconPath();
  std::atomic<DWORD> browser_ = 0;
  std::mutex mutex_;
  std::condition_variable wake_;
  bool closed_ = false;
  bool rescan_ = false;
  std::vector<std::wstring> changed_;
  std::map<std::wstring, ComPtr<IAudioSessionManager2>> managers_;
};

AudioSessionLabel::AudioSessionLabel() : watcher_(Make<Watcher>()) {
  thread_ = std::thread([watcher = watcher_] { watcher->run(); });
}

AudioSessionLabel::~AudioSessionLabel() {
  watcher_->close();
  thread_.join();
}

void AudioSessionLabel::follow(DWORD browserProcessId) { watcher_->follow(browserProcessId); }
