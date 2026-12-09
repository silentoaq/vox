#include "desktopLyrics.h"

#include <windowsx.h>

#include <algorithm>
#include <cmath>

#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>

#include "appIcon.h"
#include "files.h"
#include "text.h"

using namespace winrt::Windows::Data::Json;

namespace {

constexpr wchar_t kClass[] = APP_ID L".desktopLyrics";
constexpr UINT_PTR kLockTimer = 2;
constexpr UINT kLockPollMs = 150;
constexpr int kEdge = 8;
constexpr double kFontStep = 4;
constexpr double kSmallestFont = 8;
constexpr int kDefaultWidth = 1000;
constexpr int kStartHeight = 180;
constexpr int kBottomMargin = 48;

HWND keptOnTop = nullptr;

void CALLBACK windowEvent(HWINEVENTHOOK, DWORD event, HWND hwnd, LONG object, LONG, DWORD, DWORD) {
  if (!keptOnTop || !IsWindowVisible(keptOnTop)) return;
  if (event == EVENT_OBJECT_SHOW &&
      (object != OBJID_WINDOW || !hwnd || GetAncestor(hwnd, GA_ROOT) != hwnd ||
       (GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TOOLWINDOW)))
    return;
  SetWindowPos(keptOnTop, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

}

DesktopLyrics::DesktopLyrics(HINSTANCE instance, Command command, Failed failed)
    : command_(std::move(command)),
      view_(
        L"desktop",
        [this, failed = std::move(failed)](const std::wstring& step, HRESULT hr) {
          settings_.visible = false;
          ShowWindow(hwnd_, SW_HIDE);
          saveSettings();
          updateLockWatch();
          failed(tr(Text::DesktopLyricsFailed, {step, hexText(static_cast<unsigned long>(hr))}));
        },
        [this](const JsonObject& message) { received(message); }) {
  loadSettings();

  WNDCLASSEXW wc{sizeof wc};
  wc.lpfnWndProc = proc;
  wc.hInstance = instance;
  wc.lpszClassName = kClass;
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.hIcon = appIcon(instance, SM_CXICON);
  wc.hIconSm = appIcon(instance, SM_CXSMICON);
  RegisterClassExW(&wc);
  CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP | WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                  kClass, APP_NAME, WS_POPUP | WS_THICKFRAME, 0, 0, 1, 1, nullptr, nullptr, instance, this);
  SetLayeredWindowAttributes(hwnd_, 0, 255, LWA_ALPHA);
  height_ = MulDiv(kStartHeight, GetDpiForWindow(hwnd_), 96);
  placeWindow();
  applyLocked();
  updateLockWatch();
  sendState();
  if (settings_.visible) ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
  keptOnTop = hwnd_;
  for (DWORD event : {EVENT_SYSTEM_FOREGROUND, EVENT_OBJECT_SHOW})
    windowHooks_.push_back(
      SetWinEventHook(event, event, nullptr, windowEvent, 0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS));
}

DesktopLyrics::~DesktopLyrics() {
  for (HWINEVENTHOOK hook : windowHooks_) UnhookWinEvent(hook);
  keptOnTop = nullptr;
  view_.destroy();
}

void DesktopLyrics::attach(ICoreWebView2Environment* environment) {
  environment_ = environment;
  if (settings_.visible) ensureView();
}

void DesktopLyrics::ensureView() {
  if (environment_ && !view_.created()) view_.create(hwnd_, environment_.Get());
}

#pragma region settings

void DesktopLyrics::loadSettings() {
  auto text = readUtf8File(appDataDir() + L"\\desktopLyrics.json");
  if (!text) return;
  JsonObject json;
  if (!JsonObject::TryParse(*text, json)) return;
  settings_.x = int(json.GetNamedNumber(L"x", settings_.x));
  settings_.y = int(json.GetNamedNumber(L"y", settings_.y));
  settings_.width = int(json.GetNamedNumber(L"width", settings_.width));
  settings_.fontSize = json.GetNamedNumber(L"fontSize", settings_.fontSize);
  settings_.look.sung = UINT32(json.GetNamedNumber(L"sung", settings_.look.sung));
  settings_.look.unsung = UINT32(json.GetNamedNumber(L"unsung", settings_.look.unsung));
  settings_.look.outline = UINT32(json.GetNamedNumber(L"outline", settings_.look.outline));
  settings_.look.outlineWidth = float(json.GetNamedNumber(L"outlineWidth", settings_.look.outlineWidth));
  settings_.look.weight = int(json.GetNamedNumber(L"weight", settings_.look.weight));
  settings_.look.backgroundOn = json.GetNamedBoolean(L"backgroundOn", settings_.look.backgroundOn);
  settings_.look.background = UINT32(json.GetNamedNumber(L"background", settings_.look.background));
  settings_.visible = json.GetNamedBoolean(L"visible", settings_.visible);
  settings_.locked = json.GetNamedBoolean(L"locked", settings_.locked);
}

void DesktopLyrics::saveSettings() {
  JsonObject json;
  json.SetNamedValue(L"x", JsonValue::CreateNumberValue(settings_.x));
  json.SetNamedValue(L"y", JsonValue::CreateNumberValue(settings_.y));
  json.SetNamedValue(L"width", JsonValue::CreateNumberValue(settings_.width));
  json.SetNamedValue(L"fontSize", JsonValue::CreateNumberValue(settings_.fontSize));
  json.SetNamedValue(L"sung", JsonValue::CreateNumberValue(settings_.look.sung));
  json.SetNamedValue(L"unsung", JsonValue::CreateNumberValue(settings_.look.unsung));
  json.SetNamedValue(L"outline", JsonValue::CreateNumberValue(settings_.look.outline));
  json.SetNamedValue(L"outlineWidth", JsonValue::CreateNumberValue(settings_.look.outlineWidth));
  json.SetNamedValue(L"weight", JsonValue::CreateNumberValue(settings_.look.weight));
  json.SetNamedValue(L"backgroundOn", JsonValue::CreateBooleanValue(settings_.look.backgroundOn));
  json.SetNamedValue(L"background", JsonValue::CreateNumberValue(settings_.look.background));
  json.SetNamedValue(L"visible", JsonValue::CreateBooleanValue(settings_.visible));
  json.SetNamedValue(L"locked", JsonValue::CreateBooleanValue(settings_.locked));
  writeUtf8File(appDataDir() + L"\\desktopLyrics.json", std::wstring(json.Stringify()));
}

#pragma endregion

#pragma region window

void DesktopLyrics::placeWindow() {
  RECT work;
  SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
  const UINT dpi = GetDpiForWindow(hwnd_);
  if (settings_.width <= 0) settings_.width = MulDiv(kDefaultWidth, dpi, 96);
  POINT saved{settings_.x + settings_.width / 2, settings_.y + height_ / 2};
  if (settings_.x == INT_MIN || !MonitorFromPoint(saved, MONITOR_DEFAULTTONULL)) {
    settings_.x = work.left + (work.right - work.left - settings_.width) / 2;
    settings_.y = work.bottom - height_ - MulDiv(kBottomMargin, dpi, 96);
  }
  SetWindowPos(hwnd_, HWND_TOPMOST, settings_.x, settings_.y, settings_.width, height_, SWP_NOACTIVATE);
}

void DesktopLyrics::received(const JsonObject& message) {
  const std::wstring type(message.GetNamedString(L"type"));
  if (type != L"layout") throw winrt::hresult_invalid_argument(L"桌面歌詞頁送來不認得的訊息：" + type);
  buttons_.clear();
  for (const auto& item : message.GetNamedArray(L"buttons")) {
    const JsonObject button = item.GetObject();
    buttons_.push_back({std::wstring(button.GetNamedString(L"action")),
                        RECT{LONG(button.GetNamedNumber(L"left")), LONG(button.GetNamedNumber(L"top")),
                             LONG(std::ceil(button.GetNamedNumber(L"right"))), LONG(std::ceil(button.GetNamedNumber(L"bottom")))}});
  }
  hoveredButton_ = -1;
  minWidth_ = int(std::ceil(message.GetNamedNumber(L"minWidth")));
  height_ = int(std::ceil(message.GetNamedNumber(L"height")));
  RECT window;
  GetWindowRect(hwnd_, &window);
  const int width = window.right - window.left;
  if (width >= minWidth_ && window.bottom - window.top == height_) return;
  settings_.x = window.left;
  settings_.y = window.top;
  settings_.width = width;
  if (width < minWidth_) {
    settings_.x -= (minWidth_ - width) / 2;
    settings_.width = minWidth_;
  }
  SetWindowPos(hwnd_, nullptr, settings_.x, settings_.y, settings_.width, height_, SWP_NOZORDER | SWP_NOACTIVATE);
  saveSettings();
}

void DesktopLyrics::sendState() {
  JsonObject state;
  state.SetNamedValue(L"type", JsonValue::CreateStringValue(L"desktop"));
  state.SetNamedValue(L"fontSize", JsonValue::CreateNumberValue(settings_.fontSize));
  state.SetNamedValue(L"hovered", JsonValue::CreateBooleanValue(hovered_ && !settings_.locked));
  state.SetNamedValue(L"button",
                      JsonValue::CreateStringValue(hoveredButton_ >= 0 ? buttons_[hoveredButton_].action : std::wstring()));
  state.SetNamedValue(L"locked", JsonValue::CreateBooleanValue(settings_.locked));
  state.SetNamedValue(L"lockHover", JsonValue::CreateBooleanValue(lockHover_));
  state.SetNamedValue(L"overUnlock", JsonValue::CreateBooleanValue(overUnlock_));
  view_.send(L"desktop", std::wstring(state.Stringify()));
}

int DesktopLyrics::buttonAt(POINT client) const {
  for (size_t i = 0; i < buttons_.size(); ++i)
    if (PtInRect(&buttons_[i].rect, client)) return int(i);
  return -1;
}

const DesktopLyrics::Button* DesktopLyrics::lockButton() const {
  for (const auto& button : buttons_)
    if (button.action == L"lock") return &button;
  return nullptr;
}

void DesktopLyrics::applyLocked() {
  LONG_PTR style = GetWindowLongPtrW(hwnd_, GWL_EXSTYLE);
  style = settings_.locked && !overUnlock_ ? style | WS_EX_TRANSPARENT : style & ~WS_EX_TRANSPARENT;
  SetWindowLongPtrW(hwnd_, GWL_EXSTYLE, style);
}

void DesktopLyrics::updateLockWatch() {
  if (settings_.visible && settings_.locked) SetTimer(hwnd_, kLockTimer, kLockPollMs, nullptr);
  else KillTimer(hwnd_, kLockTimer);
}

void DesktopLyrics::pollLockHover() {
  POINT cursor;
  GetCursorPos(&cursor);
  RECT window;
  GetWindowRect(hwnd_, &window);
  const bool inside = PtInRect(&window, cursor) != FALSE;
  const Button* lock = lockButton();
  POINT client{cursor.x - window.left, cursor.y - window.top};
  const bool over = inside && lock && PtInRect(&lock->rect, client);
  if (inside == lockHover_ && over == overUnlock_) return;
  lockHover_ = inside;
  overUnlock_ = over;
  applyLocked();
  sendState();
}

void DesktopLyrics::setVisible(bool visible) {
  settings_.visible = visible;
  ShowWindow(hwnd_, visible ? SW_SHOWNOACTIVATE : SW_HIDE);
  if (visible) ensureView();
  saveSettings();
  updateLockWatch();
}

void DesktopLyrics::setLocked(bool locked) {
  settings_.locked = locked;
  hovered_ = false;
  hoveredButton_ = -1;
  lockHover_ = false;
  overUnlock_ = false;
  applyLocked();
  saveSettings();
  updateLockWatch();
  sendState();
}

void DesktopLyrics::setLook(const LyricLook& look, bool save) {
  settings_.look = look;
  if (save) saveSettings();
}

void DesktopLyrics::press(const std::wstring& action) {
  if (action == L"smaller" || action == L"bigger") {
    settings_.fontSize = std::max(kSmallestFont, settings_.fontSize + (action == L"bigger" ? kFontStep : -kFontStep));
    saveSettings();
    sendState();
    return;
  }
  if (action == L"lock") {
    setLocked(true);
    command_(L"state");
    return;
  }
  if (action == L"close") {
    setVisible(false);
    command_(L"state");
    return;
  }
  command_(action);
}

#pragma endregion

#pragma region messages

LRESULT CALLBACK DesktopLyrics::proc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
  if (message == WM_NCCREATE) {
    auto* self = static_cast<DesktopLyrics*>(reinterpret_cast<CREATESTRUCTW*>(lparam)->lpCreateParams);
    self->hwnd_ = hwnd;
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
  }
  auto* self = reinterpret_cast<DesktopLyrics*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  return self ? self->handle(message, wparam, lparam) : DefWindowProcW(hwnd, message, wparam, lparam);
}

LRESULT DesktopLyrics::handle(UINT message, WPARAM wparam, LPARAM lparam) {
  switch (message) {
    case WM_NCCALCSIZE:
      if (wparam) return 0;
      break;
    case WM_NCHITTEST: {
      if (settings_.locked) return overUnlock_ ? HTCLIENT : HTTRANSPARENT;
      POINT point{GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)};
      ScreenToClient(hwnd_, &point);
      RECT client;
      GetClientRect(hwnd_, &client);
      const int edge = MulDiv(kEdge, GetDpiForWindow(hwnd_), 96);
      if (point.x < edge) return HTLEFT;
      if (point.x >= client.right - edge) return HTRIGHT;
      if (hovered_ && buttonAt(point) >= 0) return HTCLIENT;
      return HTCAPTION;
    }
    case WM_MOUSEACTIVATE:
      return MA_NOACTIVATE;
    case WM_MOUSEMOVE:
    case WM_NCMOUSEMOVE: {
      if (settings_.locked) return 0;
      TRACKMOUSEEVENT track{sizeof track, DWORD(TME_LEAVE | (message == WM_NCMOUSEMOVE ? TME_NONCLIENT : 0)), hwnd_, 0};
      TrackMouseEvent(&track);
      POINT point;
      GetCursorPos(&point);
      ScreenToClient(hwnd_, &point);
      const int button = message == WM_MOUSEMOVE ? buttonAt(point) : -1;
      if (hovered_ && button == hoveredButton_) return 0;
      hovered_ = true;
      hoveredButton_ = button;
      sendState();
      return 0;
    }
    case WM_MOUSELEAVE:
    case WM_NCMOUSELEAVE: {
      POINT point;
      GetCursorPos(&point);
      RECT window;
      GetWindowRect(hwnd_, &window);
      if (PtInRect(&window, point)) return 0;
      hovered_ = false;
      hoveredButton_ = -1;
      sendState();
      return 0;
    }
    case WM_LBUTTONUP: {
      if (settings_.locked) {
        if (overUnlock_) {
          setLocked(false);
          command_(L"state");
        }
        return 0;
      }
      POINT point{GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)};
      const int index = buttonAt(point);
      if (index >= 0) press(buttons_[index].action);
      return 0;
    }
    case WM_NCLBUTTONDBLCLK:
    case WM_NCRBUTTONUP:
    case WM_CONTEXTMENU:
      return 0;
    case WM_GETMINMAXINFO:
      reinterpret_cast<MINMAXINFO*>(lparam)->ptMinTrackSize.x = minWidth_;
      return 0;
    case WM_WINDOWPOSCHANGING: {
      auto* pos = reinterpret_cast<WINDOWPOS*>(lparam);
      if (!(pos->flags & SWP_NOSIZE)) pos->cy = height_;
      return 0;
    }
    case WM_SIZE:
      view_.resize(LOWORD(lparam), HIWORD(lparam));
      return 0;
    case WM_EXITSIZEMOVE: {
      RECT window;
      GetWindowRect(hwnd_, &window);
      settings_.x = window.left;
      settings_.y = window.top;
      settings_.width = window.right - window.left;
      saveSettings();
      return 0;
    }
    case WM_DPICHANGED: {
      auto* rect = reinterpret_cast<RECT*>(lparam);
      settings_.width = rect->right - rect->left;
      height_ = rect->bottom - rect->top;
      SetWindowPos(hwnd_, nullptr, rect->left, rect->top, settings_.width, height_, SWP_NOZORDER | SWP_NOACTIVATE);
      return 0;
    }
    case WM_TIMER:
      if (wparam == kLockTimer) pollLockHover();
      return 0;
  }
  return DefWindowProcW(hwnd_, message, wparam, lparam);
}

#pragma endregion
