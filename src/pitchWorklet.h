#pragma once
#include <wrl.h>

#include <string>

#include "WebView2.h"

inline constexpr wchar_t kPitchWorkletPath[] = L"/" APP_ID L"-pitch-worklet.js";

void servePitchWorklet(ICoreWebView2* webview, ICoreWebView2Environment* env, const std::string& worklet, const wchar_t* origin);
