#pragma once
#include <initializer_list>
#include <string>

#define VOX_TEXTS(X) \
  X(LoginTitle, L"登入 {0}", L"登录 {0}", L"Sign in to {0}") \
  X(LoginWindowFailed, L"登入視窗開不起來（0x{0}）", L"登录窗口打不开（0x{0}）", L"The sign-in window couldn't open (0x{0})") \
  X(StartFailed, L"{0} 開不起來：{1}（0x{2}）", L"{0} 无法启动：{1}（0x{2}）", L"{0} couldn't start: {1} (0x{2})") \
  X(StartFailedReason, L"{0} 開不起來：{1}", L"{0} 无法启动：{1}", L"{0} couldn't start: {1}") \
  X(StepReadPlayerScript, L"讀不到嵌入播放器的腳本", L"读不到嵌入播放器的脚本", L"the embedded player script is missing") \
  X(StepParseEffects, L"effectsGraph.js 格式不對", L"effectsGraph.js 格式不对", L"effectsGraph.js is malformed") \
  X(StepReopenUnelevated, L"改用一般權限重開失敗", L"改用普通权限重新打开失败", L"couldn't reopen without administrator rights") \
  X(StepStartWebView, L"WebView2 啟動失敗", L"WebView2 启动失败", L"WebView2 failed to start") \
  X(StepCreateWebView, L"WebView2 視窗建立失敗", L"WebView2 窗口创建失败", L"the WebView2 window couldn't be created") \
  X(StepInjectScript, L"嵌入播放器的腳本注入失敗", L"嵌入播放器的脚本注入失败", L"the embedded player script couldn't be injected") \
  X(StepListOutputDevices, L"無法取得輸出裝置清單", L"无法获取输出设备列表", L"the list of output devices isn't available") \
  X(UnzipStart, L"無法啟動解壓縮，錯誤碼 {0}", L"无法启动解压，错误码 {0}", L"Couldn't start extraction (error {0})") \
  X(UnzipFailed, L"解壓縮失敗，結束碼 {0}", L"解压失败，退出码 {0}", L"Extraction failed (exit code {0})") \
  X(VbCableDownload, L"VB-Cable 下載失敗：{0}", L"VB-Cable 下载失败：{0}", L"Couldn't download VB-Cable: {0}") \
  X(VbCableMismatch, L"VB-Cable 安裝包跟官方版本不符", L"VB-Cable 安装包跟官方版本不符", L"The VB-Cable package doesn't match the official one") \
  X(LyricsUnlock, L"解鎖", L"解锁", L"Unlock") \
  X(LyricsRestart, L"重唱", L"重唱", L"Restart") \
  X(LyricsPause, L"暫停", L"暂停", L"Pause") \
  X(LyricsPlay, L"播放", L"播放", L"Play") \
  X(LyricsSkip, L"切歌", L"切歌", L"Skip") \
  X(LyricsEarlier, L"提前", L"提前", L"Earlier") \
  X(LyricsLater, L"延後", L"延后", L"Later") \
  X(LyricsColor, L"顏色", L"颜色", L"Color") \
  X(LyricsDynamic, L"動態", L"动态", L"Dynamic") \
  X(LyricsWipe, L"刷色", L"刷色", L"Wipe") \
  X(LyricsLock, L"鎖定", L"锁定", L"Lock") \
  X(DesktopLyricsFailed, L"桌面歌詞開不起來：{0} 失敗，錯誤碼 {1}", L"桌面歌词无法打开：{0} 失败，错误码 {1}", L"The desktop lyrics couldn't open: {0} failed (error {1})") \
  X(LyricsOutputFailed, L"直播歌詞視窗開不起來：{0} 失敗，錯誤碼 {1}", L"直播歌词窗口无法打开：{0} 失败，错误码 {1}", L"The stream lyrics window couldn't open: {0} failed (error {1})") \
  X(VbCableStart, L"VB-Cable 安裝程式開不起來，錯誤碼 {0}", L"VB-Cable 安装程序无法启动，错误码 {0}", L"The VB-Cable installer couldn't start (error {0})") \
  X(VbCableFailed, L"VB-Cable 安裝失敗，錯誤碼 {0}", L"VB-Cable 安装失败，错误码 {0}", L"VB-Cable install failed (error {0})") \
  X(VbCableDefaultsRead, L"讀不到預設音訊裝置，錯誤碼 {0}", L"读不到默认音频设备，错误码 {0}", L"Couldn't read the default audio devices (error {0})") \
  X(VbCableDefaultsRestore, L"預設音訊裝置沒能改回來，錯誤碼 {0}", L"默认音频设备没能改回来，错误码 {0}", L"Couldn't switch the default audio devices back (error {0})") \
  X(FilesBroken, L"Vox 的檔案不完整，開不起來。請重新安裝 Vox，按「確定」下載安裝程式。", \
    L"Vox 的文件不完整，无法启动。请重新安装 Vox，点击“确定”下载安装程序。", \
    L"Some of Vox's files are missing, so it can't start. Reinstall Vox: click OK to download the installer.") \
  X(InstanceStuck, L"有一個 Vox 卡在背景沒有回應，這次開不起來。請重新安裝 Vox，安裝時會把它關掉。按「確定」下載安裝程式。", \
    L"有一个 Vox 卡在后台没有响应，这次无法启动。请重新安装 Vox，安装时会把它关掉。点击“确定”下载安装程序。", \
    L"Another Vox is stuck in the background and not responding, so Vox can't start. Reinstall Vox and the installer will close it. Click OK to download the installer.")

enum class Text {
#define VOX_TEXT_ID(id, zhTw, zhCn, en) id,
  VOX_TEXTS(VOX_TEXT_ID)
#undef VOX_TEXT_ID
};

inline constexpr wchar_t kSystemLanguage[] = L"system";

std::wstring languageId();
std::wstring languageSetting();
bool chooseLanguage(const std::wstring& setting);
const wchar_t* tr(Text id);
std::wstring tr(Text id, std::initializer_list<std::wstring> args);
std::wstring hexText(unsigned long value);
