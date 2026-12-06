#pragma once
#include <windows.h>
#include <wrl.h>

#include <functional>
#include <string>
#include <vector>

#include "WebView2.h"
#include "lyricsView.h"

struct LyricLook {
  UINT32 sung = 0x3AD38A;
  UINT32 unsung = 0xFFFFFF;
  UINT32 outline = 0x000000;
  float outlineWidth = 0.12f;
  int weight = 700;
  bool backgroundOn = false;
  UINT32 background = 0x101012;
};

class DesktopLyrics {
public:
  using Command = std::function<void(const std::wstring& action)>;
  using Failed = std::function<void(const std::wstring& error)>;

  DesktopLyrics(HINSTANCE instance, Command command, Failed failed);
  ~DesktopLyrics();

  void attach(ICoreWebView2Environment* environment);
  bool visible() const { return settings_.visible; }
  bool locked() const { return settings_.locked; }
  const LyricLook& look() const { return settings_.look; }
  void setLook(const LyricLook& look, bool save);
  void setVisible(bool visible);
  void setLocked(bool locked);
  void send(const std::wstring& type, const std::wstring& json) { view_.send(type, json); }

private:
  struct Settings {
    int x = INT_MIN;
    int y = INT_MIN;
    int width = 0;
    double fontSize = 40;
    LyricLook look;
    bool visible = false;
    bool locked = false;
  };

  struct Button {
    std::wstring action;
    RECT rect;
  };

  static LRESULT CALLBACK proc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam);
  LRESULT handle(UINT message, WPARAM wparam, LPARAM lparam);

  void loadSettings();
  void saveSettings();
  void placeWindow();
  void ensureView();
  void received(const winrt::Windows::Data::Json::JsonObject& message);
  void sendState();
  void applyLocked();
  void updateLockWatch();
  void pollLockHover();
  int buttonAt(POINT client) const;
  const Button* lockButton() const;
  void press(const std::wstring& action);

  HWND hwnd_ = nullptr;
  Command command_;
  LyricsView view_;
  Settings settings_;
  Microsoft::WRL::ComPtr<ICoreWebView2Environment> environment_;
  std::vector<HWINEVENTHOOK> windowHooks_;
  std::vector<Button> buttons_;
  int height_ = 0;
  int minWidth_ = 0;
  bool hovered_ = false;
  int hoveredButton_ = -1;
  bool lockHover_ = false;
  bool overUnlock_ = false;
};
