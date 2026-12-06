#include "lyricsOutput.h"

#include "appIcon.h"
#include "text.h"

namespace {

constexpr wchar_t kClass[] = APP_ID L".lyricsOutput";
constexpr wchar_t kTitle[] = L"Vox Lyrics Output";

}

LyricsOutput::LyricsOutput(HINSTANCE instance, Activate activate, Closed closed)
    : instance_(instance),
      activate_(std::move(activate)),
      closed_(std::move(closed)),
      view_(
        L"output",
        [this](const std::wstring& step, HRESULT hr) {
          destroy();
          closed_(tr(Text::LyricsOutputFailed, {step, hexText(static_cast<unsigned long>(hr))}));
        },
        [](const winrt::Windows::Data::Json::JsonObject&) { throw winrt::hresult_invalid_argument(L"直播歌詞頁不該送訊息"); }) {
  WNDCLASSEXW wc{sizeof wc};
  wc.lpfnWndProc = proc;
  wc.hInstance = instance;
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.hIcon = appIcon(instance, SM_CXICON);
  wc.hIconSm = appIcon(instance, SM_CXSMICON);
  wc.lpszClassName = kClass;
  RegisterClassExW(&wc);
}

LyricsOutput::~LyricsOutput() { destroy(); }

void LyricsOutput::attach(ICoreWebView2Environment* environment) { environment_ = environment; }

void LyricsOutput::setVisible(bool visible) {
  if (visible == this->visible()) return;
  if (visible) create();
  else destroy();
}

void LyricsOutput::resize(int width, int height) {
  width_ = width;
  height_ = height;
  if (hwnd_) SetWindowPos(hwnd_, nullptr, 0, 0, width_, height_, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
}

void LyricsOutput::create() {
  RECT work{};
  SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
  hwnd_ = CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP | WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST, kClass, kTitle,
                          WS_POPUP, work.left, work.top, width_, height_, nullptr, nullptr, instance_, this);
  if (!hwnd_) {
    closed_(tr(Text::LyricsOutputFailed, {L"CreateWindowEx", hexText(GetLastError())}));
    return;
  }
  SetLayeredWindowAttributes(hwnd_, 0, 0, LWA_ALPHA);
  ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
  view_.create(hwnd_, environment_.Get());
}

void LyricsOutput::destroy() {
  view_.destroy();
  if (!hwnd_) return;
  HWND hwnd = hwnd_;
  hwnd_ = nullptr;
  DestroyWindow(hwnd);
}

LRESULT CALLBACK LyricsOutput::proc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
  if (message == WM_NCCREATE)
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, LONG_PTR(reinterpret_cast<CREATESTRUCTW*>(lparam)->lpCreateParams));
  auto* self = reinterpret_cast<LyricsOutput*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  if (!self || self->hwnd_ != hwnd) return DefWindowProcW(hwnd, message, wparam, lparam);
  return self->handle(message, wparam, lparam);
}

LRESULT LyricsOutput::handle(UINT message, WPARAM wparam, LPARAM lparam) {
  switch (message) {
    case WM_SIZE:
      if (wparam == SIZE_MINIMIZED) {
        ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
        return 0;
      }
      view_.resize(LOWORD(lparam), HIWORD(lparam));
      return 0;
    case WM_ACTIVATE:
      if (LOWORD(wparam) != WA_INACTIVE) activate_();
      return 0;
    case WM_CLOSE:
      destroy();
      closed_({});
      return 0;
  }
  return DefWindowProcW(hwnd_, message, wparam, lparam);
}
