# Vox

Windows 和 Mac 上的桌面 KTV 播放器。歌來自 YouTube Music 和 Spotify，歌詞逐字跟著唱，還能去人聲、升降調。

Vox 是用 C++ 寫的小程式，畫面交給系統內建的網頁元件，Windows 用 WebView2、Mac 用 WebKit，所以不用帶一整份瀏覽器。

## 功能

- **點歌**：搜尋 YouTube 或 Spotify，排進待播清單，可以插播、置頂；全部播完會自動接相似的歌。YouTube 搜的是 YouTube Music 的歌曲和影片，不帶登入的帳號，歌名和歌手都對得上的排最前面，其次是歌名一樣的，歌名後面的副標題不算；打「歌名/歌手」會先挑歌手對得上的。YouTube 的歌在 Vox 裡開 YouTube 網站的播放頁來播，上傳者不讓別的網站嵌入的影片也播得了。播放頁播到別的影片，或 15 秒沒在播，Vox 會重開播放頁接著原本的秒數播；連續重開 2 次還是不行就跳下一首。播放頁載入不了時不跳歌，畫面提示無法連線，等 1 秒重開，還是不行就每次多等一倍，到載入為止；按播放、換歌或網路恢復時馬上重開。經過都寫進紀錄。
- **逐字歌詞**：唱到哪個字就亮到哪個字。字體、顏色、邊框、行數、橫書直書都能調。
- **伴唱**：在自己的電腦上把人聲分離出來，人聲音量可以從 0 調到 100。每首歌首次播放需要預先處理，先下載音訊並分離人聲，完成後才開始播放；處理過的歌曲會儲存在這台電腦，之後可直接播放。目前只支援 YouTube 的歌。開著時約多用 1 顆 CPU 核心、1.5 GB 記憶體。Windows 上伴奏和人聲可以各自指定輸出裝置，也可以各自另送一份到 [VB-Cable](https://www.vb-cable.com)，直播軟體的音訊來源選 CABLE Output 就收得到；沒開伴唱時，原唱照伴奏的設定走。VB-Cable 是 VB-Audio 的捐款軟體，Vox 會從它的官網下載並直接裝好，不用重新開機。
- **升降調與音效**：逐首記住調了幾個半音；內建等化器和殘響。
- **桌面歌詞**：一條浮在所有視窗上面的歌詞，可以鎖定，滑鼠會穿過去。
- **直播歌詞**：Windows 上可以另開一個桌面上看不見的「Vox Lyrics Output」視窗，直播軟體用視窗擷取選它，歌詞就帶透明疊上直播畫面；擷取不支援透明的軟體可以改成綠幕。樣式跟主畫面的歌詞一樣。
- **收藏、歌單、播放歷史**：存在這台電腦上；登入後也能用 YouTube、Spotify 帳號裡的歌單。
- **給其他程式用**：`vox://` 連結可以叫它點歌、播放、暫停；正在播什麼會報給系統的媒體控制，逐字歌詞存成檔案。
- **語言**：繁體中文、简体中文、English，預設跟著系統。歌詞的繁簡、歌名和歌單的顯示語言、預設字型也跟著換。

## 安裝

### Windows

下載 [VoxSetup.exe](https://vox.lichitdev.com/latest/VoxSetup.exe) 執行。

- 需要 Windows 10 或 11（64 位元）和 WebView2 Runtime。Windows 11 內建，Windows 10 大多也已經有，沒有的話到[微軟的下載頁](https://developer.microsoft.com/microsoft-edge/webview2/)裝。
- 不需要系統管理員權限。預設裝在 `%LOCALAPPDATA%\Programs\Vox`，安裝時可以改位置。
- 被以系統管理員權限開啟時，例如由以系統管理員身分執行的程式透過 `vox://` 連結開啟，Vox 會改用桌面的權限重開自己，跟從桌面點開一樣。
- 之後會自動更新：Vox 開著時每小時檢查一次，有新版就在背景下載，關掉 Vox 時裝好。新版會先完整放進安裝資料夾，確認每個檔都在才換上，裝到一半斷電或關機，留下的還是原本那版。正在裝的時候打開 Vox，會先開原本那版，下次開才換上新版。
- 開不起來或更新沒成功時，紀錄在 `%LOCALAPPDATA%\Vox`，一天一個檔，檔名是 `vox-年月日.log`，例如 `vox-20261223.log`。
- 解除安裝在 Windows 的「應用程式」裡。最後會問要不要一併刪除收藏、歌單、播放紀錄和登入資料，選「否」就保留。

### Mac

下載 [Vox.dmg](https://vox.lichitdev.com/mac)，打開後把 Vox 拖進「應用程式」。

- 需要 macOS 13 以上和 Apple 晶片（M1 以後）。Intel 的 Mac 不支援，因為伴唱用的 ONNX Runtime 只出 Apple 晶片的版本。
- Vox 沒有經過 Apple 公證，第一次打開會被擋下：到「系統設定」的「隱私權與安全性」，在說 Vox 被阻擋的那一行按「仍要打開」。之後就能直接打開。
- 放在「應用程式」裡才會自動更新：Vox 開著時每小時檢查一次，有新版就在背景下載，關掉 Vox 時換成新版。
- 解除安裝是把 Vox 從「應用程式」丟到垃圾桶；收藏、歌單這些資料在 `~/Library/Application Support/Vox`，要一併刪掉就刪這個資料夾。

## 登入是選用的

不登入也能點歌、唱歌。右上角的帳號按鈕可以登入 YouTube 或 Spotify：

- **YouTube**：可以用帳號裡的歌單，在 YouTube 上能播的影片都會帶進來，包括短片。
- **Spotify**：沒登入只能試聽 30 秒，登入後可以聽完整首歌、用帳號裡的歌單。

登入是在 Vox 開的視窗裡直接連到 Google 或 Spotify，登入資料只存在這台電腦。Vox 不會把登入資料或聽歌紀錄傳給作者，它連到 `vox.lichitdev.com` 只為了下載更新。

## 給其他程式用

叫 Vox 做事用 `vox://` 連結；要知道正在播什麼，讀系統的媒體控制和 Vox 存的歌詞檔。

### 連結

```
vox://open
vox://queue?query=晴天/周杰倫
vox://queue?query=晴天/周杰倫&source=spotify&insert=true
vox://queue?source=ytm&id=QoXDQa9L12A
vox://command?action=pause
vox://dequeue?query=晴天/周杰倫
vox://dequeue?source=ytm&id=QoXDQa9L12A
```

- `open`：打開 Vox，已經開著就把視窗叫到前面。
- `queue`：把歌加進待播清單，沒在播就直接播。`query` 給歌名，加入搜尋結果裡排第一的那首：歌名前後接著那首歌的歌手、合起來剛好是 `query` 的最前面，例如「晴天 周杰倫」；其次是歌名跟 `query` 一樣的；同一級裡照平台自己的排序，兩級都沒有也是。歌名帶副標題的，整個歌名和副標題前面那段都拿來比，例如「不放 - 電視劇 : 鐘樓愛人 片頭曲」也算「不放」；寫成「歌名/歌手」時只在歌手或上傳者符合的裡面挑，一首都不符合才看全部；英文的歌手名要整個字對上，「en」對不到「Tseng」；加上 `source` 就只在那個平台搜，可以是 `ytm` 或 `spotify`，不給就用 Vox 搜尋框目前選的平台。知道是哪一首的話，也可以給 `source` 加 `id`。加 `insert=true` 會排到下一首。
- `command`：`action` 可以是 `play`、`pause`、`next`。
- `dequeue`：從待播清單移除一首。給 `query` 會移除用同一段 `query` 點的那首，也可以給 `source` 加 `id`。有好幾首符合就移除最前面那首。

中文可以直接寫，也可以做網址編碼。除了 `open`，Vox 沒開的話會在背景開起來，不會搶走目前視窗的焦點。連結照收到的順序一個一個做。做不到時 Vox 會跳提示，但要的狀態本來就是那樣的不跳，例如沒在播時暫停、要移除的歌已經不在清單裡。

Windows 在安裝時會在 `HKEY_CURRENT_USER\Software\Classes\vox` 登記，從 `HKEY_CLASSES_ROOT\vox\shell\open\command` 也讀得到。Mac 在 Vox 放進「應用程式」後由系統自己登記，用 `open "vox://..."` 就能叫它。

### 正在播什麼

Vox 開著時會在 Windows 的媒體控制登記一個工作階段，`SourceAppUserModelId` 是 `Vox.exe`。用 `GlobalSystemMediaTransportControlsSessionManager` 讀：

- 歌名、歌手、專輯、封面。
- 播放狀態：`Playing`、`Paused`；換歌、拖進度條、緩衝時是 `Changing`；沒有歌時是 `Stopped`。
- 時間軸：`Position` 是 `LastUpdatedTime` 那一刻播到的位置，`EndTime` 是歌曲長度。播放中不會一直更新，現在播到哪要自己算：`Position + (現在 − LastUpdatedTime)`。換歌、暫停、拖進度條時會立刻更新。

鍵盤的媒體鍵和 Windows 的媒體控制面板也能播放、暫停、下一首。

Mac 上會報給系統的「正在播放」，控制中心和鍵盤的媒體鍵都能播放、暫停、下一首。

### 歌詞檔

正在播的歌的逐字歌詞存在 `lyrics.json`，Windows 在 `%LOCALAPPDATA%\Vox`，Mac 在 `~/Library/Application Support/Vox`，換歌、歌詞載好、在 Vox 裡調歌詞快慢時會整個重寫：

```json
{ "title": "晴天", "artist": "周杰倫", "source": "ytm", "id": "…", "state": "ready",
  "lines": [ { "start": 21350, "text": "故事的小黃花",
               "chars": [ { "start": 21350, "end": 21700, "text": "故" }, … ] } ] }
```

- `title`、`artist` 跟媒體控制裡的一樣，用來確認是同一首。換歌時會先寫好這個檔，媒體控制才換成新歌。
- `requestedAs`：這首是用 `vox://queue?query=` 點進來的話，是那段 `query`，一字不改；不是的話沒有這個欄位。
- `cover`：封面的 https 網址，跟 Vox 畫面上的同一張；沒有封面就沒有這個欄位。
- `state` 是 `ready`、`loading`、`error`、`none` 其中一個，不是 `ready` 時 `lines` 是空的。
- 時間都是毫秒，已經對好媒體控制的播放位置，直接拿位置來比就好。唱到哪一句：找 `start` 不超過播放位置的最後一行；唱到哪個字：看每個字的 `start` 和 `end`。

## 從原始碼建置

Windows 需要 Visual Studio（含「使用 C++ 的桌面開發」）、CMake 3.25 以上。

```
powershell -ExecutionPolicy Bypass -File scripts\deps.ps1
cmake -S . -B build
cmake --build build --config Release --target vox vox-separate
build\Release\Vox.exe
```

`scripts\deps.ps1` 會把 WebView2 SDK、ONNX Runtime、Opus、NSIS 等相依元件和伴唱模型下載到 `deps\`。開發時加 `-DVOX_DEVTOOLS=ON` 可以開 DevTools。

Mac 需要 Xcode 的命令列工具、CMake 3.25 以上：

```
sh scripts/deps.sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
open build/Vox.app
```

Mac 的畫面由 Vox 在本機 `localhost:47391` 開的伺服器提供，只接受本機連線。

程式分五塊：

- `src\`：Windows 的視窗、WebView2、帳號、桌面歌詞、媒體控制、更新。
- `mac\`：Mac 的同一套功能，用 AppKit 和 WebKit。
- `separate\`：人聲分離，獨立的執行檔。
- `ui\`：畫面，沒有建置步驟的 HTML、CSS、JavaScript。升降調在瀏覽器的聲音執行緒上跑，建置時會把 SoundTouch 和 `ui\js\pitchWorklet.js` 合成 `vox-pitch-worklet.js`。
- `scripts\installer.nsi`：NSIS 安裝程式，也負責解除安裝。安裝資料夾最上層的 `Vox.exe` 是 `src\launcher.cpp` 編出的啟動程式，程式本體在 `current\`。安裝程式把新版解到 `next\`，啟動程式在 Vox 沒開時把 `current\` 換成它，再開 `current\Vox.exe`。安裝程式從開始裝到裝完握著 `Local\vox.install`，兩個安裝程式不會同時裝，Vox 也靠它和 `next\` 分辨新版是還在裝、等著換上，還是沒裝成功。

### 翻譯

畫面上的字在 `ui\locales\*.json`，原生程式的錯誤訊息在 `src\text.h`，安裝程式的字在 `scripts\installer.nsi`。各地用當地慣用的說法，不是逐字轉換。改完跑一次檢查，三種語言的句子和參數要對得上：

```
python scripts\checkLocales.py
```

字型清單在 `ui\js\fonts.json`。簡體字齊全的字型要標 `"simplified": true`，简体中文介面只會列出這些。

### 伴唱模型

`scripts\deps.ps1` 下載的模型是 Demucs 的 `hdemucs_mmi` 轉成 ONNX 的版本，權重存成半精度，一次處理 431 × 1024 個取樣點，大約 10 秒。要自己轉一份：

```
pip install demucs onnx onnxruntime
python scripts\exportModel.py core.onnx 431
python scripts\halfWeights.py core.onnx deps\models\demucs-hdemucs_mmi-10s.onnx
```

兩支腳本各會印出轉換前後的最大誤差。發布的模型是用 demucs 4.1.0、torch 2.15.0、onnx 1.23.2 轉的。

### 發版

更新檔有簽章，Vox 只接受用對應私鑰簽過的版本。私鑰不放在這個 repo 裡，存在 GitHub Actions 的密鑰。

推上 `main` 時，GitHub Actions 的 `build` 流程會建 Windows 安裝檔和 Mac 版。發版是從 `main` 手動執行 `build`：建好之後把安裝程式和 `Vox.zip` 的雜湊寫進 `update.json`、`mac.json` 並簽章，傳到 Cloudflare R2，打標籤、建 GitHub Release，再清掉 R2 上兩天前留下、已經沒在用的檔案。從其他分支執行只建置、不發版。

發版用到這些 Actions 密鑰：

| 密鑰 | 內容 |
|---|---|
| `UPDATE_KEY` | 更新簽章的私鑰，base64 |
| `R2_ACCESS_KEY_ID`、`R2_SECRET_ACCESS_KEY` | 能讀寫 `vox-releases` 桶的 R2 金鑰 |
| `R2_ENDPOINT` | R2 的 S3 端點 |

只要 Windows 安裝檔、不發版，用 `scripts\package.ps1 -Version <版本> -Setup <輸出的安裝檔> -Work <暫存資料夾>`。

版本號是發版當天的台北日期，像 `2026.11.16`，同一天再發一次就是 `2026.11.16.1`，照 git 標籤自己算。更新網址改 `CMakeLists.txt` 的 `VOX_UPDATE_URL`。

### 下載頁

`vox.lichitdev.com` 的首頁在 `site\`，是一支 Cloudflare Worker：首頁和圖是靜態檔案，`/latest/VoxSetup.exe` 和 `/latest/Vox.dmg` 從 R2 讀出來回傳，不讓 CDN 快取、下載的檔名固定。改完在 `site\` 跑：

```
npx wrangler deploy
```

## 資料放在哪裡

| 內容 | Windows | Mac |
|---|---|---|
| 收藏、歌單、播放紀錄、設定 | `%LOCALAPPDATA%\Vox` | `~/Library/Application Support/Vox` |
| 登入資料 | `%LOCALAPPDATA%\Vox\WebView2` | `~/Library/WebKit/com.lichitdev.vox` |
| 分離好的伴奏 | `%LOCALAPPDATA%\Vox\stems` | `~/Library/Application Support/Vox/stems` |
| 下載好、還沒裝的新版 | `%LOCALAPPDATA%\Vox\update` | `~/Library/Application Support/Vox/update` |

## 授權

Vox 以 [GPL-3.0](LICENSE) 釋出。

用到的第三方元件有 WebView2、ONNX Runtime、Opus、libopusenc、PocketFFT、SoundTouch、opencc-js，各自的授權條款全文在安裝資料夾的 `THIRD_PARTY_NOTICES.txt`，Mac 在 `Vox.app/Contents/Resources` 裡。人聲分離用的是 Meta Research 的 [Demucs](https://github.com/facebookresearch/demucs) 模型，伴唱的音訊由 [yt-dlp](https://github.com/yt-dlp/yt-dlp) 下載。

Vox 是獨立的專案，跟 YouTube、Google、Spotify 沒有關係。
