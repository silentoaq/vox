#pragma once
#include <windows.h>
#include <wrl.h>

#include <functional>
#include <string>

#include "WebView2.h"
#include "lyricsView.h"

class LyricsOutput {
public:
  using Activate = std::function<void()>;
  using Closed = std::function<void(const std::wstring& error)>;

  LyricsOutput(HINSTANCE instance, Activate activate, Closed closed);
  ~LyricsOutput();

  void attach(ICoreWebView2Environment* environment);
  void setVisible(bool visible);
  bool visible() const { return hwnd_ != nullptr; }
  void resize(int width, int height);
  void send(const std::wstring& type, const std::wstring& json) { view_.send(type, json); }

private:
  static LRESULT CALLBACK proc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam);
  LRESULT handle(UINT message, WPARAM wparam, LPARAM lparam);
  void create();
  void destroy();

  HINSTANCE instance_;
  Activate activate_;
  Closed closed_;
  LyricsView view_;
  HWND hwnd_ = nullptr;
  int width_ = 1600;
  int height_ = 300;
  Microsoft::WRL::ComPtr<ICoreWebView2Environment> environment_;
};
