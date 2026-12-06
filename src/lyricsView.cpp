#include "lyricsView.h"

#include "files.h"
#include "lockdown.h"

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;
using winrt::Windows::Data::Json::JsonObject;

namespace {

constexpr wchar_t kHostName[] = APP_ID L".localhost";
constexpr wchar_t kPageOrigin[] = L"https://" APP_ID L".localhost/";
constexpr COREWEBVIEW2_COLOR kClear = {0, 0, 0, 0};

}

LyricsView::LyricsView(const wchar_t* mode, Failed failed, Received received)
    : url_(std::wstring(kPageOrigin) + L"lyrics.html?mode=" + mode), failed_(std::move(failed)), received_(std::move(received)) {}

LyricsView::~LyricsView() { destroy(); }

void LyricsView::send(const std::wstring& type, const std::wstring& json) {
  latest_[type] = json;
  if (ready_) webview_->PostWebMessageAsJson(json.c_str());
}

void LyricsView::resize(int width, int height) {
  if (!controller_) return;
  RECT bounds{0, 0, width, height};
  controller_->put_Bounds(bounds);
}

void LyricsView::create(HWND hwnd, ICoreWebView2Environment* environment) {
  hwnd_ = hwnd;
  HRESULT hr = DCompositionCreateDevice(nullptr, IID_PPV_ARGS(&dcomp_));
  if (SUCCEEDED(hr)) hr = dcomp_->CreateTargetForHwnd(hwnd_, TRUE, &target_);
  if (SUCCEEDED(hr)) hr = dcomp_->CreateVisual(&visual_);
  if (SUCCEEDED(hr)) hr = target_->SetRoot(visual_.Get());
  if (FAILED(hr)) {
    fail(L"DirectComposition", hr);
    return;
  }

  ComPtr<ICoreWebView2Environment3> environment3;
  ComPtr<ICoreWebView2Environment>(environment).As(&environment3);
  const unsigned generation = ++generation_;
  hr = environment3->CreateCoreWebView2CompositionController(
    hwnd_, Callback<ICoreWebView2CreateCoreWebView2CompositionControllerCompletedHandler>(
             [this, generation](HRESULT result, ICoreWebView2CompositionController* composition) -> HRESULT {
               if (generation != generation_) {
                 if (SUCCEEDED(result)) {
                   ComPtr<ICoreWebView2Controller> stale;
                   ComPtr<ICoreWebView2CompositionController>(composition).As(&stale);
                   stale->Close();
                 }
                 return S_OK;
               }
               if (FAILED(result)) {
                 fail(L"CreateCoreWebView2CompositionController", result);
                 return S_OK;
               }
               composition_ = composition;
               composition_->put_RootVisualTarget(visual_.Get());
               dcomp_->Commit();
               composition_.As(&controller_);
               ComPtr<ICoreWebView2Controller2> controller2;
               controller_.As(&controller2);
               controller2->put_DefaultBackgroundColor(kClear);
               RECT client{};
               GetClientRect(hwnd_, &client);
               controller_->put_Bounds(client);
               controller_->put_IsVisible(TRUE);
               controller_->get_CoreWebView2(&webview_);
               lockDown(webview_.Get());
               ComPtr<ICoreWebView2_3> webview3;
               webview_.As(&webview3);
               webview3->SetVirtualHostNameToFolderMapping(kHostName, (exeDir() + L"\\ui").c_str(),
                                                           COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_DENY);
               webview_->add_NavigationCompleted(
                 Callback<ICoreWebView2NavigationCompletedEventHandler>(
                   [this](ICoreWebView2*, ICoreWebView2NavigationCompletedEventArgs* args) -> HRESULT {
                     BOOL ok = FALSE;
                     args->get_IsSuccess(&ok);
                     if (!ok) {
                       COREWEBVIEW2_WEB_ERROR_STATUS status{};
                       args->get_WebErrorStatus(&status);
                       fail(L"Navigate", HRESULT(status));
                       return S_OK;
                     }
                     ready_ = true;
                     for (const auto& [type, json] : latest_) webview_->PostWebMessageAsJson(json.c_str());
                     return S_OK;
                   })
                   .Get(),
                 nullptr);
               webview_->add_WebMessageReceived(
                 Callback<ICoreWebView2WebMessageReceivedEventHandler>(
                   [this](ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* args) -> HRESULT {
                     LPWSTR source = nullptr;
                     args->get_Source(&source);
                     const bool ours = std::wstring_view(source).starts_with(kPageOrigin);
                     CoTaskMemFree(source);
                     if (!ours) return S_OK;
                     LPWSTR json = nullptr;
                     args->get_WebMessageAsJson(&json);
                     try {
                       received_(JsonObject::Parse(json));
                     } catch (const winrt::hresult_error& e) {
                       OutputDebugStringW((L"歌詞頁訊息格式錯誤：" + std::wstring(e.message()) + L"\n").c_str());
                     }
                     CoTaskMemFree(json);
                     return S_OK;
                   })
                   .Get(),
                 nullptr);
               return webview_->Navigate(url_.c_str());
             })
             .Get());
  if (FAILED(hr)) fail(L"CreateCoreWebView2CompositionController", hr);
}

void LyricsView::destroy() {
  ++generation_;
  ready_ = false;
  if (controller_) controller_->Close();
  webview_.Reset();
  controller_.Reset();
  composition_.Reset();
  visual_.Reset();
  target_.Reset();
  dcomp_.Reset();
  hwnd_ = nullptr;
}

void LyricsView::fail(const wchar_t* step, HRESULT hr) {
  destroy();
  failed_(step, hr);
}
