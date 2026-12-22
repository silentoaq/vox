#include "mainWindow.h"

#include <dwmapi.h>

#include <algorithm>
#include <cmath>
#include <thread>
#include <utility>

#include "WebView2EnvironmentOptions.h"
#include "appIcon.h"
#include "files.h"
#include "link.h"
#include "lockdown.h"
#include "log.h"
#include "pitchWorklet.h"
#include "vbcable.h"

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;
using Microsoft::WRL::Make;
using namespace winrt::Windows::Data::Json;

namespace {

constexpr wchar_t kHostName[] = APP_ID L".localhost";
constexpr wchar_t kStemsHostName[] = L"stems." APP_ID L".localhost";
constexpr wchar_t kPageUrl[] = L"https://" APP_ID L".localhost/index.html";
constexpr wchar_t kPageOrigin[] = L"https://" APP_ID L".localhost/";
constexpr wchar_t kPageSite[] = L"https://" APP_ID L".localhost";
constexpr wchar_t kPitchWorkletFile[] = L"\\" APP_ID L"-pitch-worklet.js";
constexpr wchar_t kSpotifyOrigin[] = L"https://open.spotify.com";
constexpr wchar_t kYouTubeOrigin[] = L"https://www.youtube.com";
constexpr COREWEBVIEW2_COLOR kBackground = {255, 0x0d, 0x0d, 0x10};
constexpr COREWEBVIEW2_COLOR kSeeThrough = {0, 0, 0, 0};
constexpr wchar_t kVideoChannel[] =
  L"const videoChannel = { post: (message) => window.chrome.webview.postMessage(message), "
  L"listen: (handler) => window.chrome.webview.addEventListener('message', (e) => handler(e.data)) };\n";
constexpr int kMinWidth = 960;
constexpr int kMinHeight = 620;
constexpr int kStartWidth = 1360;
constexpr int kStartHeight = 860;

std::wstring hexOfColor(UINT32 rgb) {
  wchar_t text[8];
  swprintf_s(text, L"#%06X", rgb & 0xFFFFFF);
  return text;
}

UINT32 colorOfHex(const std::wstring& hex) {
  if (hex.size() != 7 || hex[0] != L'#' || hex.find_first_not_of(L"0123456789abcdefABCDEF", 1) != std::wstring::npos)
    throw winrt::hresult_invalid_argument(L"顏色格式不對：" + hex);
  return UINT32(std::stoul(hex.substr(1), nullptr, 16));
}

}

MainWindow::MainWindow(HINSTANCE instance) {
  WNDCLASSEXW wc{};
  wc.cbSize = sizeof wc;
  wc.lpfnWndProc = proc;
  wc.hInstance = instance;
  wc.lpszClassName = kWindowClass;
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.hIcon = appIcon(instance, SM_CXICON);
  wc.hIconSm = appIcon(instance, SM_CXSMICON);
  wc.hbrBackground = CreateSolidBrush(RGB(kBackground.R, kBackground.G, kBackground.B));
  RegisterClassExW(&wc);

  UINT dpi = GetDpiForSystem();
  RECT work;
  SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
  const int width = std::min(MulDiv(kStartWidth, dpi, 96), int(work.right - work.left));
  const int height = std::min(MulDiv(kStartHeight, dpi, 96), int(work.bottom - work.top));
  CreateWindowExW(0, kWindowClass, APP_NAME, WS_OVERLAPPEDWINDOW, work.left + (work.right - work.left - width) / 2,
                  work.top + (work.bottom - work.top - height) / 2, width, height, nullptr, nullptr, instance, this);
  BOOL dark = TRUE;
  DwmSetWindowAttribute(hwnd_, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof dark);

  accounts_ = std::make_unique<Accounts>(instance, hwnd_, [this](const std::wstring& site) {
    JsonObject params;
    params.SetNamedValue(L"site", JsonValue::CreateStringValue(site));
    bridge_->emit(L"account", params);
  });
  bridge_ = std::make_unique<Bridge>(
    hwnd_,
    [this](const std::wstring& json) {
      if (webview_) webview_->PostWebMessageAsJson(json.c_str());
    },
    [this](HttpRequest request, std::function<void(HttpRequest)> next) {
      accounts_->decorate(std::move(request), std::move(next));
    });
  lyrics_ = std::make_unique<DesktopLyrics>(
    instance,
    [this](const std::wstring& action) {
      if (action == L"state") {
        bridge_->emit(L"desktopLyricsState", desktopLyricsState());
        return;
      }
      control(action);
    },
    [this](const std::wstring& error) {
      JsonObject state = desktopLyricsState();
      state.SetNamedValue(L"error", JsonValue::CreateStringValue(error));
      bridge_->emit(L"desktopLyricsState", state);
    });
  output_ = std::make_unique<LyricsOutput>(
    instance, [this] { activate(); },
    [this](const std::wstring& error) {
      JsonObject state;
      state.SetNamedValue(L"visible", JsonValue::CreateBooleanValue(false));
      if (!error.empty()) state.SetNamedValue(L"error", JsonValue::CreateStringValue(error));
      bridge_->emit(L"lyricsOutputState", state);
    });
  karaoke_ = std::make_unique<Karaoke>(hwnd_, [this](const KaraokeStatus& status) {
    JsonObject params;
    params.SetNamedValue(L"id", JsonValue::CreateStringValue(status.id));
    params.SetNamedValue(L"state", JsonValue::CreateStringValue(status.state));
    params.SetNamedValue(L"segment", JsonValue::CreateNumberValue(status.segment));
    params.SetNamedValue(L"total", JsonValue::CreateNumberValue(status.total));
    params.SetNamedValue(L"stride", JsonValue::CreateNumberValue(status.stride));
    params.SetNamedValue(L"samples", JsonValue::CreateNumberValue(status.samples));
    params.SetNamedValue(L"message", JsonValue::CreateStringValue(status.message));
    params.SetNamedValue(L"progress", JsonValue::CreateNumberValue(status.progress));
    bridge_->emit(L"karaoke", params);
  });
  nowPlaying_ = std::make_unique<NowPlaying>(hwnd_, [this](const std::wstring& action) {
    runOnUi([this, action] { control(action); });
  });
  updater_ = std::make_unique<Updater>([this](const UpdateStatus& status) {
    runOnUi([this, status] {
      JsonObject params;
      params.SetNamedValue(L"state", JsonValue::CreateStringValue(status.state));
      params.SetNamedValue(L"version", JsonValue::CreateStringValue(status.version));
      params.SetNamedValue(L"message", JsonValue::CreateStringValue(status.message));
      bridge_->emit(L"update", params);
    });
  });
  video_ = std::make_unique<VideoView>(instance, hwnd_, [this](const JsonObject& message) { bridge_->emit(L"video", message); });
  registerMethods();
  createWebView();
}

void MainWindow::control(const std::wstring& action) {
  JsonObject params;
  params.SetNamedValue(L"action", JsonValue::CreateStringValue(action));
  bridge_->emit(L"control", params);
}

Bridge::JsonObject MainWindow::desktopLyricsState() const {
  JsonObject state;
  state.SetNamedValue(L"visible", JsonValue::CreateBooleanValue(lyrics_->visible()));
  state.SetNamedValue(L"locked", JsonValue::CreateBooleanValue(lyrics_->locked()));
  const LyricLook& look = lyrics_->look();
  state.SetNamedValue(L"sung", JsonValue::CreateStringValue(hexOfColor(look.sung)));
  state.SetNamedValue(L"unsung", JsonValue::CreateStringValue(hexOfColor(look.unsung)));
  state.SetNamedValue(L"outline", JsonValue::CreateStringValue(hexOfColor(look.outline)));
  state.SetNamedValue(L"outlineWidth", JsonValue::CreateNumberValue(look.outlineWidth));
  state.SetNamedValue(L"weight", JsonValue::CreateNumberValue(look.weight));
  state.SetNamedValue(L"backgroundOn", JsonValue::CreateBooleanValue(look.backgroundOn));
  state.SetNamedValue(L"background", JsonValue::CreateStringValue(hexOfColor(look.background)));
  return state;
}

Bridge::JsonObject MainWindow::languageState() const {
  JsonObject state;
  state.SetNamedValue(L"setting", JsonValue::CreateStringValue(languageSetting()));
  state.SetNamedValue(L"active", JsonValue::CreateStringValue(languageId()));
  return state;
}

Bridge::JsonObject MainWindow::windowState() const {
  JsonObject state;
  state.SetNamedValue(L"shown", JsonValue::CreateBooleanValue(windowShown_));
  return state;
}

void MainWindow::syncShown() {
  const bool shown = IsWindowVisible(hwnd_) && !IsIconic(hwnd_);
  if (shown == windowShown_) return;
  windowShown_ = shown;
  if (pageReady_) bridge_->emit(L"window", windowState());
}

void MainWindow::registerMethods() {
  bridge_->on(L"ready", [this](const JsonObject&) {
    pageReady_ = true;
    sendPendingLinks();
    updater_->started();
    JsonObject result;
    result.SetNamedValue(L"desktopLyrics", desktopLyricsState());
    result.SetNamedValue(L"window", windowState());
    result.SetNamedValue(L"stems", JsonValue::CreateStringValue(std::wstring(L"https://") + kStemsHostName));
    result.SetNamedValue(L"outputDevices", JsonValue::CreateBooleanValue(true));
    result.SetNamedValue(L"lyricsPages", JsonValue::CreateBooleanValue(true));
    return result;
  });
  bridge_->on(L"language.get", [this](const JsonObject&) { return languageState(); });
  bridge_->on(L"language.set", [this](const JsonObject& params) {
    const std::wstring setting(params.GetNamedString(L"setting"));
    if (!chooseLanguage(setting)) throw winrt::hresult_invalid_argument(L"沒有這個語言：" + setting);
    return languageState();
  });
  bridge_->on(L"nowPlaying.track", [this](const JsonObject& params) {
    const std::wstring title(params.GetNamedString(L"title"));
    if (title.empty()) nowPlaying_->clearTrack();
    else
      nowPlaying_->setTrack({title, std::wstring(params.GetNamedString(L"artist")), std::wstring(params.GetNamedString(L"album")),
                             std::wstring(params.GetNamedString(L"cover"))});
    return JsonObject();
  });
  bridge_->on(L"nowPlaying.playback", [this](const JsonObject& params) {
    nowPlaying_->setPlayback(std::wstring(params.GetNamedString(L"state")), params.GetNamedNumber(L"position"),
                             params.GetNamedNumber(L"duration"));
    return JsonObject();
  });
  bridge_->on(L"nowPlaying.lyrics", [this](const JsonObject& params) {
    nowPlaying_->setLyrics(std::wstring(params.GetNamedString(L"text")));
    return JsonObject();
  });
  bridge_->onAsync(L"karaoke.prepare", [this](const JsonObject& params, Bridge::Respond respond, Bridge::Fail) {
    std::wstring id(params.GetNamedString(L"id"));
    double from = params.GetNamedNumber(L"from");
    bool urgent = params.GetNamedBoolean(L"urgent");
    accounts_->signedIn(L"youtube", [this, id, from, urgent, respond](bool signedIn) {
      if (!signedIn) {
        karaoke_->prepare(id, from, urgent, {});
        respond(JsonObject());
        return;
      }
      accounts_->netscapeCookies(L"youtube", [this, id, from, urgent, respond](std::string cookies) {
        karaoke_->prepare(id, from, urgent, std::move(cookies));
        respond(JsonObject());
      });
    });
  });
  bridge_->on(L"video.place", [this](const JsonObject& params) {
    const double scale = params.GetNamedNumber(L"scale");
    const double x = params.GetNamedNumber(L"x") * scale;
    const double y = params.GetNamedNumber(L"y") * scale;
    video_->place({LONG(std::lround(x)), LONG(std::lround(y)), LONG(std::lround(x + params.GetNamedNumber(L"width") * scale)),
                   LONG(std::lround(y + params.GetNamedNumber(L"height") * scale))},
                  params.GetNamedBoolean(L"visible"));
    return JsonObject();
  });
  bridge_->on(L"video.open", [this](const JsonObject& params) {
    video_->open(std::wstring(params.GetNamedString(L"id")));
    return JsonObject();
  });
  bridge_->on(L"video.send", [this](const JsonObject& params) {
    video_->send(std::wstring(params.GetNamedObject(L"message").Stringify()));
    return JsonObject();
  });
  bridge_->on(L"log.write", [](const JsonObject& params) {
    writeLog(std::wstring(params.GetNamedString(L"line")));
    return JsonObject();
  });
  bridge_->on(L"karaoke.drop", [this](const JsonObject& params) {
    karaoke_->drop(std::wstring(params.GetNamedString(L"id")));
    return JsonObject();
  });
  bridge_->on(L"karaoke.fail", [this](const JsonObject& params) {
    karaoke_->fail(std::wstring(params.GetNamedString(L"id")), std::wstring(params.GetNamedString(L"message")));
    return JsonObject();
  });
  bridge_->onAsync(L"account.state", [this](const JsonObject& params, Bridge::Respond respond, Bridge::Fail) {
    accounts_->signedIn(std::wstring(params.GetNamedString(L"site")), [respond](bool signedIn) {
      JsonObject result;
      result.SetNamedValue(L"signedIn", JsonValue::CreateBooleanValue(signedIn));
      respond(result);
    });
  });
  bridge_->on(L"account.login", [this](const JsonObject& params) {
    accounts_->login(std::wstring(params.GetNamedString(L"site")));
    return JsonObject();
  });
  bridge_->onAsync(L"account.logout", [this](const JsonObject& params, Bridge::Respond respond, Bridge::Fail) {
    accounts_->logout(std::wstring(params.GetNamedString(L"site")), [respond] { respond(JsonObject()); });
  });
  bridge_->on(L"library.load", [](const JsonObject&) {
    auto text = readUtf8File(appDataDir() + L"\\library.json");
    JsonObject result;
    result.SetNamedValue(L"text", JsonValue::CreateStringValue(text ? *text : std::wstring()));
    return result;
  });
  bridge_->on(L"library.save", [](const JsonObject& params) {
    writeUtf8File(appDataDir() + L"\\library.json", std::wstring(params.GetNamedString(L"text")));
    return JsonObject();
  });
  bridge_->on(L"desktopLyrics.look", [this](const JsonObject& params) {
    LyricLook look;
    look.sung = colorOfHex(std::wstring(params.GetNamedString(L"sung")));
    look.unsung = colorOfHex(std::wstring(params.GetNamedString(L"unsung")));
    look.outline = colorOfHex(std::wstring(params.GetNamedString(L"outline")));
    look.outlineWidth = float(params.GetNamedNumber(L"outlineWidth"));
    look.weight = int(params.GetNamedNumber(L"weight"));
    look.backgroundOn = params.GetNamedBoolean(L"backgroundOn");
    look.background = colorOfHex(std::wstring(params.GetNamedString(L"background")));
    lyrics_->setLook(look, params.GetNamedBoolean(L"save"));
    return JsonObject();
  });
  bridge_->on(L"desktopLyrics.set", [this](const JsonObject& params) {
    if (params.HasKey(L"visible")) lyrics_->setVisible(params.GetNamedBoolean(L"visible"));
    if (params.HasKey(L"locked")) lyrics_->setLocked(params.GetNamedBoolean(L"locked"));
    return desktopLyricsState();
  });
  bridge_->on(L"lyricsOutput.set", [this](const JsonObject& params) {
    output_->setVisible(params.GetNamedBoolean(L"visible"));
    JsonObject state;
    state.SetNamedValue(L"visible", JsonValue::CreateBooleanValue(output_->visible()));
    return state;
  });
  bridge_->on(L"lyricsPages.send", [this](const JsonObject& params) {
    JsonObject message = params.GetNamedObject(L"message");
    const std::wstring type(message.GetNamedString(L"type"));
    if (type == L"style") {
      JsonObject frame = message.GetNamedObject(L"frame");
      output_->resize(int(frame.GetNamedNumber(L"width")), int(frame.GetNamedNumber(L"height")));
    }
    const std::wstring json(message.Stringify());
    output_->send(type, json);
    lyrics_->send(type, json);
    return JsonObject();
  });
  bridge_->onAsync(L"vbcable.install", [this](const JsonObject&, Bridge::Respond respond, Bridge::Fail fail) {
    std::thread([this, respond, fail] {
      VbCableResult result = installVbCable(hwnd_);
      runOnUi([result, respond, fail] {
        if (!result.error.empty()) {
          fail(result.error);
          return;
        }
        JsonObject reply;
        reply.SetNamedValue(L"cancelled", JsonValue::CreateBooleanValue(result.cancelled));
        respond(reply);
      });
    }).detach();
  });
}

MainWindow::~MainWindow() {
  if (controller_) controller_->Close();
  if (browserProcess_) CloseHandle(browserProcess_);
}

HANDLE MainWindow::releaseBrowserProcess() { return std::exchange(browserProcess_, nullptr); }

bool MainWindow::runOnUi(std::function<void()> task) {
  auto owned = std::make_unique<std::function<void()>>(std::move(task));
  if (!PostMessageW(hwnd_, WM_APP_RUN, 0, reinterpret_cast<LPARAM>(owned.get()))) return false;
  owned.release();
  return true;
}

void MainWindow::show(int command) { ShowWindow(hwnd_, command); }

void MainWindow::openLink(const std::wstring& link) {
  auto request = requestOfLink(link);
  if (!request) {
    OutputDebugStringW((L"看不懂的連結：" + link + L"\n").c_str());
    return;
  }
  pendingLinks_.push_back(*request);
  if (pageReady_) sendPendingLinks();
}

void MainWindow::sendPendingLinks() {
  for (const auto& link : pendingLinks_) {
    JsonObject params;
    params.SetNamedValue(L"kind", JsonValue::CreateStringValue(link.kind));
    params.SetNamedValue(L"request", link.request);
    bridge_->emit(L"link", params);
  }
  pendingLinks_.clear();
}

void MainWindow::activate() {
  if (IsIconic(hwnd_)) ShowWindow(hwnd_, SW_RESTORE);
  SetForegroundWindow(hwnd_);
}

HRESULT MainWindow::fatal(Text step, HRESULT hr) {
  const std::wstring message = tr(Text::StartFailed, {APP_NAME, tr(step), hexText(hr)});
  writeLog(message);
  MessageBoxW(hwnd_, message.c_str(), APP_NAME, MB_ICONERROR);
  DestroyWindow(hwnd_);
  return hr;
}

void MainWindow::createWebView() {
  auto pitchWorklet = readUtf8File(exeDir() + L"\\ui" + kPitchWorkletFile);
  auto effectsGraph = readUtf8File(exeDir() + L"\\ui\\js\\effectsGraph.js");
  auto mediaGraph = readUtf8File(exeDir() + L"\\ui\\inject\\mediaGraph.js");
  auto frameBody = readUtf8File(exeDir() + L"\\ui\\inject\\embedFrame.js");
  auto videoBody = readUtf8File(exeDir() + L"\\ui\\inject\\videoPage.js");
  if (!pitchWorklet || !effectsGraph || !mediaGraph || !frameBody || !videoBody) {
    fatal(Text::StepReadPlayerScript, HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND));
    return;
  }
  constexpr std::wstring_view kExport = L"\nexport ";
  std::wstring graph = L"\n" + *effectsGraph;
  if (graph.find(kExport) == std::wstring::npos) {
    fatal(Text::StepParseEffects, HRESULT_FROM_WIN32(ERROR_INVALID_DATA));
    return;
  }
  for (size_t at; (at = graph.find(kExport)) != std::wstring::npos;) graph.replace(at, kExport.size(), L"\n");
  const std::string worklet = winrt::to_string(*pitchWorklet);
  const std::wstring prelude =
    L"(() => {\nconst pitchWorkletUrl = location.origin + '" + std::wstring(kPitchWorkletPath) + L"';\n" + graph + L"\n" + *mediaGraph + L"\n";
  const std::wstring frameScript = prelude + *frameBody + L"\n})();";
  const std::wstring videoScript = prelude + kVideoChannel + *videoBody + L"\n})();";
  clearDebugArguments();
  auto options = Make<CoreWebView2EnvironmentOptions>();
  options->put_AdditionalBrowserArguments(
    L"--autoplay-policy=no-user-gesture-required --disable-renderer-backgrounding --disable-background-timer-throttling "
    L"--disable-features=HardwareMediaKeyHandling,CalculateNativeWinOcclusion");
  HRESULT hr = CreateCoreWebView2EnvironmentWithOptions(
    nullptr, (appDataDir() + L"\\WebView2").c_str(), options.Get(),
    Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
      [this, frameScript, videoScript, worklet](HRESULT result, ICoreWebView2Environment* env) -> HRESULT {
        if (FAILED(result)) return fatal(Text::StepStartWebView, result);
        ComPtr<ICoreWebView2Environment> environment(env);
        output_->attach(env);
        lyrics_->attach(env);
        video_->attach(env, videoScript, worklet, [this](HRESULT attached) {
          if (FAILED(attached)) fatal(Text::StepCreateWebView, attached);
        });
        return env->CreateCoreWebView2Controller(
          hwnd_, Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                   [this, frameScript, worklet, environment](HRESULT result, ICoreWebView2Controller* controller) -> HRESULT {
                     if (FAILED(result)) return fatal(Text::StepCreateWebView, result);
                     controller_ = controller;
                     controller_->get_CoreWebView2(&webview_);
                     lockDown(webview_.Get());
                     UINT32 browserProcess = 0;
                     webview_->get_BrowserProcessId(&browserProcess);
                     audioLabel_.follow(browserProcess);
                     browserProcess_ = OpenProcess(SYNCHRONIZE, FALSE, browserProcess);
                     if (!browserProcess_) writeLog(L"拿不到 WebView2 的程序，錯誤碼 " + std::to_wstring(GetLastError()));

                     ComPtr<ICoreWebView2_2> webview2;
                     webview_.As(&webview2);
                     ComPtr<ICoreWebView2CookieManager> cookies;
                     webview2->get_CookieManager(&cookies);
                     accounts_->attach(environment.Get(), cookies.Get());

                     ComPtr<ICoreWebView2Controller2> controller2;
                     controller_.As(&controller2);
                     controller2->put_DefaultBackgroundColor(kSeeThrough);
                     fitWebView();

                     ComPtr<ICoreWebView2_3> webview3;
                     webview_.As(&webview3);
                     webview3->SetVirtualHostNameToFolderMapping(kHostName, (exeDir() + L"\\ui").c_str(),
                                                                 COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_DENY);
                     webview3->SetVirtualHostNameToFolderMapping(kStemsHostName, Karaoke::stemsDir().c_str(),
                                                                 COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_ALLOW);
                     servePitchWorklet(webview_.Get(), environment.Get(), worklet, kSpotifyOrigin);

                     webview_->add_WebMessageReceived(
                       Callback<ICoreWebView2WebMessageReceivedEventHandler>(
                         [this](ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* args) -> HRESULT {
                           LPWSTR source = nullptr;
                           args->get_Source(&source);
                           bool ours = std::wstring_view(source).starts_with(kPageOrigin);
                           CoTaskMemFree(source);
                           if (!ours) return S_OK;
                           LPWSTR json = nullptr;
                           args->get_WebMessageAsJson(&json);
                           try {
                             bridge_->handle(json);
                           } catch (const winrt::hresult_error& e) {
                             OutputDebugStringW((L"頁面訊息格式錯誤：" + std::wstring(e.message()) + L"\n").c_str());
                           }
                           CoTaskMemFree(json);
                           return S_OK;
                         })
                         .Get(),
                       nullptr);

                     ComPtr<ICoreWebView2_13> webview13;
                     webview_.As(&webview13);
                     ComPtr<ICoreWebView2Profile> profile;
                     webview13->get_Profile(&profile);
                     ComPtr<ICoreWebView2Profile4> profile4;
                     profile.As(&profile4);
                     return profile4->SetPermissionState(
                       COREWEBVIEW2_PERMISSION_KIND_MICROPHONE, kPageSite, COREWEBVIEW2_PERMISSION_STATE_ALLOW,
                       Callback<ICoreWebView2SetPermissionStateCompletedHandler>([this, frameScript, profile4](HRESULT allowed) -> HRESULT {
                         if (FAILED(allowed)) return fatal(Text::StepListOutputDevices, allowed);
                         return profile4->SetPermissionState(
                           COREWEBVIEW2_PERMISSION_KIND_MICROPHONE, kYouTubeOrigin, COREWEBVIEW2_PERMISSION_STATE_ALLOW,
                           Callback<ICoreWebView2SetPermissionStateCompletedHandler>([this, frameScript](HRESULT allowed) -> HRESULT {
                             if (FAILED(allowed)) return fatal(Text::StepListOutputDevices, allowed);
                             return webview_->AddScriptToExecuteOnDocumentCreated(
                               frameScript.c_str(),
                               Callback<ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler>(
                                 [this](HRESULT added, LPCWSTR) -> HRESULT {
                                   if (FAILED(added)) return fatal(Text::StepInjectScript, added);
                                   return webview_->Navigate(kPageUrl);
                                 })
                                 .Get());
                           })
                             .Get());
                       })
                         .Get());
                   })
                   .Get());
      })
      .Get());
  if (FAILED(hr)) fatal(Text::StepStartWebView, hr);
}

void MainWindow::fitWebView() {
  if (!controller_) return;
  RECT bounds;
  GetClientRect(hwnd_, &bounds);
  controller_->put_Bounds(bounds);
}

LRESULT CALLBACK MainWindow::proc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
  if (message == WM_NCCREATE) {
    auto* self = static_cast<MainWindow*>(reinterpret_cast<CREATESTRUCTW*>(lparam)->lpCreateParams);
    self->hwnd_ = hwnd;
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
  }
  auto* self = reinterpret_cast<MainWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  return self ? self->handle(message, wparam, lparam) : DefWindowProcW(hwnd, message, wparam, lparam);
}

LRESULT MainWindow::handle(UINT message, WPARAM wparam, LPARAM lparam) {
  switch (message) {
    case WM_SIZE:
      if (wparam != SIZE_MINIMIZED) fitWebView();
      return 0;
    case WM_WINDOWPOSCHANGED:
      syncShown();
      break;
    case WM_DPICHANGED: {
      auto* rect = reinterpret_cast<RECT*>(lparam);
      SetWindowPos(hwnd_, nullptr, rect->left, rect->top, rect->right - rect->left, rect->bottom - rect->top,
                   SWP_NOZORDER | SWP_NOACTIVATE);
      return 0;
    }
    case WM_GETMINMAXINFO: {
      UINT dpi = GetDpiForWindow(hwnd_);
      auto* info = reinterpret_cast<MINMAXINFO*>(lparam);
      info->ptMinTrackSize = {MulDiv(kMinWidth, dpi, 96), MulDiv(kMinHeight, dpi, 96)};
      return 0;
    }
    case WM_COPYDATA: {
      auto* data = reinterpret_cast<COPYDATASTRUCT*>(lparam);
      if (data->dwData == ULONG_PTR(CopyKind::Activate)) {
        activate();
        return TRUE;
      }
      if (data->dwData == ULONG_PTR(CopyKind::Link)) {
        openLink(std::wstring(static_cast<const wchar_t*>(data->lpData), data->cbData / sizeof(wchar_t)));
        return TRUE;
      }
      return FALSE;
    }
    case WM_APP_HTTP_DONE:
      bridge_->finishHttp(lparam);
      return 0;
    case WM_APP_KARAOKE:
      karaoke_->finish(lparam);
      return 0;
    case WM_APP_RUN: {
      std::unique_ptr<std::function<void()>> task(reinterpret_cast<std::function<void()>*>(lparam));
      (*task)();
      return 0;
    }
    case WM_DESTROY:
      PostQuitMessage(0);
      return 0;
  }
  return DefWindowProcW(hwnd_, message, wparam, lparam);
}
