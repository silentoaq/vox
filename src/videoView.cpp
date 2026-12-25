#include "videoView.h"

#include <regex>

#include "lockdown.h"
#include "log.h"
#include "pitchWorklet.h"

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;
using namespace winrt::Windows::Data::Json;

namespace {

constexpr wchar_t kHostClass[] = APP_ID L".video";
constexpr wchar_t kOrigin[] = L"https://www.youtube.com";
constexpr wchar_t kWatchUrl[] = L"https://www.youtube.com/watch?v=";
constexpr COREWEBVIEW2_COLOR kBlack = {255, 0, 0, 0};
const std::wregex kVideoId(L"[A-Za-z0-9_-]{11}");

std::wstring withoutQuery(const std::wstring& uri) {
  const size_t scheme = uri.find(L"://");
  const size_t from = scheme == std::wstring::npos ? 0 : scheme + 3;
  return uri.substr(from, uri.find_first_of(L"?#", from) - from);
}

}

VideoView::VideoView(HINSTANCE instance, HWND parent, Message message) : message_(std::move(message)) {
  WNDCLASSEXW wc{};
  wc.cbSize = sizeof wc;
  wc.lpfnWndProc = DefWindowProcW;
  wc.hInstance = instance;
  wc.lpszClassName = kHostClass;
  wc.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
  RegisterClassExW(&wc);
  host_ = CreateWindowExW(0, kHostClass, L"", WS_CHILD | WS_CLIPCHILDREN, 0, 0, 0, 0, parent, nullptr, instance, nullptr);
}

void VideoView::attach(ICoreWebView2Environment* env, const std::wstring& script, const std::string& worklet,
                       std::function<void(HRESULT)> done) {
  ComPtr<ICoreWebView2Environment> environment(env);
  HRESULT hr = env->CreateCoreWebView2Controller(
    host_, Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
             [this, environment, script, worklet, done](HRESULT result, ICoreWebView2Controller* controller) -> HRESULT {
               if (FAILED(result)) {
                 done(result);
                 return S_OK;
               }
               controller_ = controller;
               controller_->get_CoreWebView2(&webview_);
               lockDown(webview_.Get());
               ComPtr<ICoreWebView2Controller2> controller2;
               controller_.As(&controller2);
               controller2->put_DefaultBackgroundColor(kBlack);
               ComPtr<ICoreWebView2Settings> settings;
               webview_->get_Settings(&settings);
               settings->put_IsStatusBarEnabled(FALSE);
               settings->put_IsZoomControlEnabled(FALSE);
               settings->put_AreDefaultContextMenusEnabled(FALSE);
               servePitchWorklet(webview_.Get(), environment.Get(), worklet, kOrigin);
               webview_->add_NewWindowRequested(
                 Callback<ICoreWebView2NewWindowRequestedEventHandler>(
                   [](ICoreWebView2*, ICoreWebView2NewWindowRequestedEventArgs* args) -> HRESULT {
                     return args->put_Handled(TRUE);
                   })
                   .Get(),
                 nullptr);
               webview_->add_WebMessageReceived(
                 Callback<ICoreWebView2WebMessageReceivedEventHandler>(
                   [this](ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* args) -> HRESULT {
                     LPWSTR source = nullptr;
                     args->get_Source(&source);
                     const bool ours = std::wstring_view(source).starts_with(std::wstring(kOrigin) + L"/");
                     CoTaskMemFree(source);
                     if (!ours) return S_OK;
                     LPWSTR json = nullptr;
                     args->get_WebMessageAsJson(&json);
                     const std::wstring text(json);
                     CoTaskMemFree(json);
                     try {
                       const JsonObject message = JsonObject::Parse(text);
                       if (message.GetNamedString(L"kind") == L"error")
                         writeLog(L"YouTube 播放頁播不了 " + std::wstring(message.GetNamedString(L"id")) + L"，錯誤 " +
                                  std::wstring(message.GetNamedValue(L"code").Stringify()));
                       message_(message);
                     } catch (const winrt::hresult_error& e) {
                       writeLog(L"YouTube 播放頁傳來看不懂的訊息：" + std::wstring(e.message()) + L"，" + text);
                     }
                     return S_OK;
                   })
                   .Get(),
                 nullptr);
               webview_->add_ProcessFailed(
                 Callback<ICoreWebView2ProcessFailedEventHandler>(
                   [this](ICoreWebView2*, ICoreWebView2ProcessFailedEventArgs* args) -> HRESULT {
                     COREWEBVIEW2_PROCESS_FAILED_KIND kind;
                     args->get_ProcessFailedKind(&kind);
                     gone(L"YouTube 播放頁的程序結束了，種類 " + std::to_wstring(int(kind)));
                     return S_OK;
                   })
                   .Get(),
                 nullptr);
               webview_->add_NavigationStarting(
                 Callback<ICoreWebView2NavigationStartingEventHandler>(
                   [this](ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs* args) -> HRESULT {
                     LPWSTR uri = nullptr;
                     args->get_Uri(&uri);
                     heading_ = uri;
                     CoTaskMemFree(uri);
                     return S_OK;
                   })
                   .Get(),
                 nullptr);
               webview_->add_NavigationCompleted(
                 Callback<ICoreWebView2NavigationCompletedEventHandler>(
                   [this](ICoreWebView2*, ICoreWebView2NavigationCompletedEventArgs* args) -> HRESULT {
                     BOOL success = FALSE;
                     args->get_IsSuccess(&success);
                     COREWEBVIEW2_WEB_ERROR_STATUS status;
                     args->get_WebErrorStatus(&status);
                     if (success || status == COREWEBVIEW2_WEB_ERROR_STATUS_OPERATION_CANCELED) return S_OK;
                     ComPtr<ICoreWebView2NavigationCompletedEventArgs2> response;
                     ComPtr<ICoreWebView2NavigationCompletedEventArgs>(args).As(&response);
                     int http = 0;
                     response->get_HttpStatusCode(&http);
                     gone(L"YouTube 播放頁載入失敗，錯誤 " + std::to_wstring(int(status)) + L"，HTTP " + std::to_wstring(http) +
                          L"，網址 " + withoutQuery(heading_));
                     return S_OK;
                   })
                   .Get(),
                 nullptr);
               apply();
               return webview_->AddScriptToExecuteOnDocumentCreated(
                 script.c_str(), Callback<ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler>(
                                   [done](HRESULT added, LPCWSTR) -> HRESULT {
                                     done(added);
                                     return S_OK;
                                   })
                                   .Get());
             })
             .Get());
  if (FAILED(hr)) done(hr);
}

void VideoView::place(const RECT& bounds, bool visible) {
  if (visible) bounds_ = bounds;
  visible_ = visible;
  apply();
}

void VideoView::apply() {
  const int width = bounds_.right - bounds_.left;
  const int height = bounds_.bottom - bounds_.top;
  SetWindowPos(host_, HWND_BOTTOM, visible_ ? bounds_.left : -width, bounds_.top, width, height,
               SWP_NOACTIVATE | SWP_SHOWWINDOW);
  if (!controller_) return;
  controller_->put_Bounds({0, 0, width, height});
  controller_->put_IsVisible(TRUE);
}

void VideoView::open(const std::wstring& id) {
  if (!std::regex_match(id, kVideoId)) throw winrt::hresult_invalid_argument(L"YouTube 影片編號格式不對：" + id);
  if (!webview_) throw winrt::hresult_illegal_method_call(L"YouTube 播放頁還沒建好");
  winrt::check_hresult(webview_->Navigate((kWatchUrl + id).c_str()));
}

void VideoView::send(const std::wstring& json) {
  if (!webview_) throw winrt::hresult_illegal_method_call(L"YouTube 播放頁還沒建好");
  winrt::check_hresult(webview_->PostWebMessageAsJson(json.c_str()));
}

void VideoView::gone(const std::wstring& message) {
  writeLog(message);
  JsonObject event;
  event.SetNamedValue(L"kind", JsonValue::CreateStringValue(L"gone"));
  event.SetNamedValue(L"message", JsonValue::CreateStringValue(message));
  message_(event);
}
