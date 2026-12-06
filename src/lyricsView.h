#pragma once
#include <windows.h>
#include <dcomp.h>
#include <wrl.h>

#include <functional>
#include <map>
#include <string>

#include <winrt/Windows.Data.Json.h>

#include "WebView2.h"

class LyricsView {
public:
  using Failed = std::function<void(const std::wstring& step, HRESULT hr)>;
  using Received = std::function<void(const winrt::Windows::Data::Json::JsonObject& message)>;

  LyricsView(const wchar_t* mode, Failed failed, Received received);
  ~LyricsView();

  void create(HWND hwnd, ICoreWebView2Environment* environment);
  void destroy();
  bool created() const { return hwnd_ != nullptr; }
  void resize(int width, int height);
  void send(const std::wstring& type, const std::wstring& json);

private:
  void fail(const wchar_t* step, HRESULT hr);

  std::wstring url_;
  Failed failed_;
  Received received_;
  HWND hwnd_ = nullptr;
  unsigned generation_ = 0;
  bool ready_ = false;
  std::map<std::wstring, std::wstring> latest_;
  Microsoft::WRL::ComPtr<IDCompositionDevice> dcomp_;
  Microsoft::WRL::ComPtr<IDCompositionTarget> target_;
  Microsoft::WRL::ComPtr<IDCompositionVisual> visual_;
  Microsoft::WRL::ComPtr<ICoreWebView2CompositionController> composition_;
  Microsoft::WRL::ComPtr<ICoreWebView2Controller> controller_;
  Microsoft::WRL::ComPtr<ICoreWebView2> webview_;
};
