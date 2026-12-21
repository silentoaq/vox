#include "pitchWorklet.h"

#include <shlwapi.h>

#include <winrt/base.h>

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;

void servePitchWorklet(ICoreWebView2* webview, ICoreWebView2Environment* env, const std::string& worklet, const wchar_t* origin) {
  ComPtr<ICoreWebView2_22> webview22;
  winrt::check_hresult(webview->QueryInterface(IID_PPV_ARGS(&webview22)));
  winrt::check_hresult(webview22->AddWebResourceRequestedFilterWithRequestSourceKinds(
    (std::wstring(origin) + kPitchWorkletPath).c_str(), COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL,
    COREWEBVIEW2_WEB_RESOURCE_REQUEST_SOURCE_KINDS_ALL));
  ComPtr<ICoreWebView2Environment> environment(env);
  winrt::check_hresult(webview->add_WebResourceRequested(
    Callback<ICoreWebView2WebResourceRequestedEventHandler>(
      [environment, worklet](ICoreWebView2*, ICoreWebView2WebResourceRequestedEventArgs* args) -> HRESULT {
        ComPtr<ICoreWebView2WebResourceRequest> request;
        args->get_Request(&request);
        LPWSTR uri = nullptr;
        request->get_Uri(&uri);
        const bool ours = std::wstring_view(uri).ends_with(kPitchWorkletPath);
        CoTaskMemFree(uri);
        if (!ours) return S_OK;
        ComPtr<IStream> body;
        body.Attach(SHCreateMemStream(reinterpret_cast<const BYTE*>(worklet.data()), UINT(worklet.size())));
        ComPtr<ICoreWebView2WebResourceResponse> response;
        HRESULT made = environment->CreateWebResourceResponse(body.Get(), 200, L"OK",
                                                              L"Content-Type: text/javascript; charset=utf-8", &response);
        if (FAILED(made)) return made;
        return args->put_Response(response.Get());
      })
      .Get(),
    nullptr));
}
