# ECUBE v1.0 HD Performance — 實機問題修正

以使用者實測的 `ECUBE_v1.0_HD_complete.zip` 為基礎。版本仍為 1.0 / Build 100，Engine API 3（接受簽章 API 2–3 目錄）。不更改分區、NVS 資料格式、OTA 公鑰、Firmware Streaming OTA 或時間排程。新增 API 3 的動畫必須先有新版引擎。若 v1.0 已發布，不可覆寫同一 release；此修正先以 USB 實測。

## 實際修改

- `LuaRender.h`：重用環向 sin/cos、lathe profile、scallop、disc、sphere 幾何資料；常數紋理雜湊移至 read-only LUT；投影係數、screen bbox 和 depth row interpolation 最佳化；盒模型重用頂點投影；保守視錐裁切，封閉曲面/可選 indexed 面背面裁切；持續慢幀才使用次格級 tessellation LOD。
- `LuaScene.h`：保留 world transforms，只有 node 或祖先改變才重算。
- `LuaAnimation.cpp`：批次 point cloud/持久 indexed mesh、lazy native scratch、Lua 32-bit-friendly number validation、較少的每幀 table 配置、增量 GC、native profiler、160ms runtime 檢查點不提高；init 另有有限準備時間。候選 triangle 和 cell-test 工作量有明確上限。暫時超量或期限錯誤保留上次完整 snapshot，最多 3 次重試，再換下一可信來源；無來源時換場景。FPS 不再把重複舊畫面當成新動畫幀。
- `animations/christmas.lua`：475 裝飾、240 雪地點移至批次點雲；五個禮物盒在 init 建立彩色 indexed mesh，蝴蝶結點雲重用；其餘生長時序、雪花、彗星、原本 48 段 / 12 層細節保留。Snow Globe / Santa Sleigh 避免可消除的每幀固定 table 建立。
- SPIFFS：開機先嘗試掛載，檢查 `spiffs` 位置 0x3d0000、大小 0x20000；記錄錯誤和 heap，失敗冷卻 30 秒避免重複嘗試。完全 FF 才自動初始化；非空白掛載失敗保留現場資料。Web 支援不清除資料的 Retry mount，或明確同意 Initialize script storage。兩者都不更動 NVS。

## 本次本機實際測試

本環境有 Linux x86-64 系統 Lua 5.4 shared library，沒有 Arduino CLI、Xtensa 工具鏈或官方 Lua 5.4.9 tarball。以本機 Lua C ABI 宣告和系統 64-bit numeric Lua 5.4 連結實際 `LuaAnimation.cpp`、渲染器、五個 Lua source 與 host mock。不是 ESP32 的 32-bit Lua VM 或實體 Flash 測試。

| Host test | Result |
|---|---|
| All built-in scenes 25,200 updates | Pass, no dropped frames / unhealthy scenes |
| Christmas 1,800 frames after full growth | Pass |
| ASan/UBSan of compiled C++ host integration | Pass (system Lua library itself is not instrumented) |
| Indexed mesh/cloud invalid indices | Pass |
| Transform cache parent changes/visibility | Pass |
| Injected timeout retains last complete snapshot and resumes | Pass |
| Repeated geometry overrun falls back after 3 retries | Pass |
| Remote script with no valid fallback signals safe scene change | Pass |
| ESP-shaped SPIFFS policy mock: nonblank preserved / explicit init / blank auto-init / unexpected partition refused | Pass |
| Signed catalog API 2 → 3, asset hash, bank staging, fallback, replay rejection | Pass (OpenSSL and mock HTTP/FS) |
| NVS regression | Pass (mock) |
| Daily OTA scheduler | Pass (host) |

Host benchmark (same machine, g++ -O2, 1,800 updates of Christmas including snapshot and periodic strip render): previous HD 2.94 s, optimized 0.72 s in measured runs (~4.1×). Desktop scheduling varies; this is **not** an ESP32 FPS prediction. Optimized Christmas last sampled update: 179 native calls, 3,478 candidate triangles, 66,219 bytes peak desktop VM allocation, zero drops. Full requested tessellation remains default; adaptive LOD may change sub-cell geometry on actual ESP32. No pixel-for-pixel equivalence claim. Logs included alongside this file.

## 安裝與實機驗收

1. 增量補丁覆蓋上一版 HD。保留 `.git/`、原本 `ECUBE_Engine/OtaPublicKey.h`、`ota/*.json`。`python scripts/prepare_lua.py` 保持共同 luaconf.h 的 32-bit config，更新 embedded scripts。
2. Arduino IDE: ESP32 PICO-D4 / Core 3.3.12 / Minimal SPIFFS / Erase All Flash Disabled。先 Verify，App 不得超過 1,966,080 bytes；不改分區。USB 燒錄；不要先推正式 tag。
3. Boot 應列印 Script storage 狀態。若 SPIFFS 不掛載：Wi-Fi settings → Web Lua → Retry mount；若確定沒有要保留的腳本，勾選同意 Initialize script storage。這只會初始化腳本分區；不要使用 Erase All Flash。非空白分區仍可能需實機手動初始化，程式不會自行擦除。
4. 若本機有舊 Christmas override，先備份再刪除 override。若已下載 API 2 簽章版本，同步 API 3 catalog 後才會使用新版遠端腳本；內建腳本也已更新。測試時確認所載入的來源。
5. 讓 Christmas 完整長成，持續播放至少 60 秒。記錄 `FPS`、`displayFPS`、`update`、`draw`、`heap`、`Lua profile`（surfaces/meshes/clouds、triangles、cellTests、LOD、dropped、peakVM）。目標 Update <=30 ms、實際新幀 FPS >=30、無持續掉幀。實際結果未保證。
6. 測試 Snow Globe、Santa Sleigh、Aquarium、Rain；切換多次，確認 heap 未持續下降。測試 Web 保存/執行 Lua、獨立簽章動畫同步、Wi-Fi/NVS 持久化與 OTA。真實 SPIFFS 格式化、斷電、網路和硬體測試仍待驗證。
