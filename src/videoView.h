#pragma once
#include <windows.h>
#include <wrl.h>

#include <functional>
#include <string>

#include <winrt/Windows.Data.Json.h>

#include "WebView2.h"

class VideoView {
public:
  using Message = std::function<void(const winrt::Windows::Data::Json::JsonObject& message)>;

  VideoView(HINSTANCE instance, HWND parent, Message message);
  void attach(ICoreWebView2Environment* env, const std::wstring& script, const std::string& worklet,
              std::function<void(HRESULT)> done);
  void place(const RECT& bounds, bool visible);
  void open(const std::wstring& id);
  void send(const std::wstring& json);

private:
  void apply();
  void gone(const std::wstring& message);

  HWND host_ = nullptr;
  Message message_;
  RECT bounds_{0, 0, 1280, 720};
  bool visible_ = false;
  std::wstring heading_;
  Microsoft::WRL::ComPtr<ICoreWebView2Controller> controller_;
  Microsoft::WRL::ComPtr<ICoreWebView2> webview_;
};
