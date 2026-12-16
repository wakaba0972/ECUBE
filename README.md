# ECUBE v1.0 — C++ / Lua Engine

C++ 原生系統及 2D/3D ASCII 引擎 + Lua 5.4 動畫腳本。由 v0.74 改版，沿用原 ECUBE Git 專案及簽章 OTA 通道。五個場景改寫為 Lua，舊 C++ 實作只留在 `legacy_native/` 供比較，不參與編譯。

**Phase 1 可交付測試版：`phase1-r2`（Engine API 4）。** 共用原生渲染器新增可重用的 retained group、批次物件實例、階層 scene graph 共用資產、材質 palette、2D stamp、粒子/路徑批次 API；現有三個 3D 腳本改用通用 API。新增腳本不需為每個場景修改 C++。仍使用 80×60 ASCII、原有 DMA、NVS、OTA 分區與簽章通道。主機測試通過，ESP32 編譯、App 大小、實機 30 FPS 與畫質尚待驗收。先 USB 測試；參考 `docs/PHASE1.md`、`docs/LUA_API.md` 和 `examples/retained_orbit.lua`。

## 快速開始（Windows / Arduino IDE）

1. 將 ZIP 解壓後合併至原 Git 工作樹，保留 `.git/`、`ECUBE_Engine/OtaPublicKey.h` 和 `ota/*.json`。刪除舊的五個原生動畫 `.cpp`（已歸檔至 `legacy_native/`），否則會重複定義工廠函式。
2. 若要保留既有 OTA 驗證能力，把原有的 `ECUBE_Engine/OtaPublicKey.h` 複製進新專案。不要重新產生簽章私鑰。若沒有複製，準備腳本會產生空白金鑰模板，韌體將不允許安裝 OTA。此 ZIP 刻意不附舊簽章索引。
3. 開啟 PowerShell，`cd` 到含 `scripts/`、`ECUBE_Engine/` 的目錄，執行：

```powershell
python scripts/prepare_lua.py
```

第一次會從 Lua 官方下載 **5.4.9** 原始碼（約 365 KiB），比對官方 SHA-256，安裝到 `ECUBE_Engine/src/lua/`，限制 Lua C 遞迴深度、在共同 luaconf.h 永久設定 LUA_32BITS=1（C 與 C++ ABI 一致）並生成內建腳本 header。只有 VM core、base、math、table 被編譯。不需要 Arduino 外部 Lua library。可用 `python scripts/prepare_lua.py --archive C:\path\lua-5.4.9.tar.gz` 使用已下載的官方檔案。官方來源：https://www.lua.org/ftp/ 。原始碼未隨本 ZIP 附上（交付環境無法下載），不可省略此步驟。

4. Arduino IDE 開啟 `ECUBE_Engine/ECUBE_Engine.ino`，使用下列與已驗證 v0.73 相同的設定：
   - ESP32 Core **3.3.12** / **ESP32 PICO-D4** (`esp32:esp32:pico32:PartitionScheme=min_spiffs`)
   - 4 MB Flash；Minimal SPIFFS (Large APPS with OTA)；PSRAM 不使用
   - Erase All Flash Before Sketch Upload = **Disabled**；Upload Speed 若不穩定使用 460800 或 115200
5. 先 Verify。App 上限 **1,966,080 bytes**；若超過上限，**不要改 Huge APP 或分區表**。使用 USB 安裝測試，先不發布。Serial 115200，`n`/`p` 或原 IMU 手勢切換。

若本機有 Arduino CLI，也可執行：

```powershell
arduino-cli compile --fqbn esp32:esp32:pico32:PartitionScheme=min_spiffs --output-dir build ECUBE_Engine
```

## 直接修改動畫，不重新燒錄

內建場景會從 Lua 腳本執行，而非呼叫舊的 C++ 動畫工廠。開機不需 SD、網路或已格式化的檔案系統。

- 切至第 2 頁 Wi-Fi Settings，等待 AP，連到 `ECUBE`，開啟 `192.168.4.1`，點選 **Lua**。
- 選擇已安裝的場景。首次使用只會自動初始化完全擦空的 128 KiB SPIFFS；若掛載失敗且不是全 FF，不會自動格式化。先按 **Retry mount (keep data)**；如確定不需要原有腳本，再勾選同意並按 **Initialize script storage**。只允許既有 0x3d0000 / 128 KiB 腳本分區，可能清除 Lua 資料，不會擦除 NVS。先備份需保留的腳本。
- 貼上/編輯 `.lua` 內容，按 Save script override，再按 Run selected slot。Run 會關閉 Wi-Fi 管理頁並開始播放；無需重編譯、OTA 或重啟。
- 可下載有效腳本、刪除 override 回復遠端簽章版本或內建版本。腳本保存前先在 VM 驗證 init、初始畫面及 8 次正常限制下的 update；載入或後續執行失敗會嘗試下一個有效來源。Lua 頁面顯示上次 Lua 錯誤、VM 用量、FPS/update/draw 與 SPIFFS 用量，Serial 亦會記錄。
- 每個 script 上限 8,192 bytes。保存採暫存檔、讀回驗證、舊檔備援及 rename；實體斷電一致性仍需實機測試。使用原本 AP-only/POST token 機制，固定 AP 密碼不是強安全邊界；只載入自己信任的腳本，請勿開放給 Internet。

### GitHub 遠端腳本同步（不需要韌體 OTA）

1. 在 `animations/` 新增或修改 `.lua`，檔名必須是小寫英數字或底線（1–20 字元）。每檔最多 8192 bytes、總計最多 40 KiB，五個原有 ID 之外最多五個新增 ID。刪除檔案會在下次成功同步時移除該遠端動畫；若刪除內建 ID，內建備援仍可由 Lua 頁面手動執行。
2. `git add animations/`、`git commit -m "Update Lua animations"`、`git pull --rebase origin main`、`git push origin main`。不改 Version.h、不打 tag、不執行韌體編譯。純 Lua 變更觸發 `.github/workflows/animations.yml`，測試腳本、使用原本 ECUBE_OTA_SIGNING_KEY 簽署 `ota/animations.json`，並把目錄提交至 main。不要手動修改簽章 JSON。
3. 裝置於開機或台灣時間午夜先檢查 Firmware；若沒有新韌體才同步 Lua，失敗沿用既有五分鐘重試。也可以在 Web Lua 頁面按 **Sync Animations**（只同步 Lua，不安裝韌體）。新目錄生效後不重啟裝置；會重新載入目前場景，找不到該 ID 時回到預設頁。
4. 新增的動態頁會出現在 Lua 管理頁及導航列表。Animation Pages 可調整下載頁彼此的順序、隱藏下載頁或設為開機預設。原有五個 ID 及 NVS cfg8 保持不變；新增頁的偏好另存在 ecube-scripts/order1，按 ID 保存。下載頁跟在內建頁之後，Wi-Fi 固定第二頁。簽章目錄移除的內建頁不再自動導航；若所有頁均隱藏/移除，Rain 仍作復原頁。
5. 同步採 ECDSA P-256 + SHA-256、硬體與 Engine API 2–4 驗證（新目錄為 API 4）、不可變 Git commit URL、拒絕低於本機有效 revision 的索引。未變更檔案從舊 bank 複製，不重新下載。通常下載至非作用中 SPIFFS bank；若目前 bank 有隔離腳本而存在上一個 bank，則保護上一個 bank，改寫目前有問題的 bank。驗證內容及 VM 初始與短期執行，讀回驗證後最後提交簽章目錄，再驗證完整 bank。開機驗證完整 bank；失敗保留原有效 bank。保留前一個完整 bank 作執行回退。SPIFFS 空間不足則同步失敗，原 bank 保留；local overrides 也占空間。全分區毀損時只剩韌體內建備援，不保證所有斷電時序均可恢復。

Firmware OTA 優先、只用於系統/C++ 引擎/內建備援改版。遠端 Lua 腳本不需 OTA App 分區或重啟。固定上限是為無 PSRAM 的 PICO-D4；並非無限制下載。

### SD 卡（可選）

`Config.h` 預設 `ECUBE_LUA_SD_ENABLED 0`，因實際 SD GPIO 未確認。確認實體接線後啟用並設定四個 GPIO；使用 HSPI（不同於 LCD 的 SPI3，LCD 沒有 CS，不可直接共用該 bus）。請避免 Flash、IMU、LCD 腳位以及會造成開機問題的 strapping pins。將腳本放入 SD 的 `/animations/`，檔名與專案 `animations/*.lua` 相同。

載入順序：SPIFFS 本機 override → 前一份本機 override (.bak) → 目前簽章遠端腳本 → 前一有效簽章腳本 → SD 同名檔（如果啟用且成功讀取）→ 內建腳本。動態頁無內建備援時會跳到其他動畫或顯示 Lua 錯誤；被刪除的 ID 不從舊 catalog 復活。Web 編輯/下載管理的是 SPIFFS 或內建版本，不會寫 SD；刪除 SPIFFS override 後，若 SD 有同名檔會使用 SD。重新選擇場景即可載入修改的腳本。SD 驅動/接線未經實機測試。

### 修改韌體內建腳本

編輯 `animations/*.lua`，再執行 `python scripts/prepare_lua.py --embed-only` 產生 `EmbeddedScripts.h`，然後編譯 C++。在 SPIFFS/SD 同名腳本存在時，會優先使用外部腳本。

## 目錄與架構

```text
ECUBE/
  ECUBE_Engine/
    ECUBE_Engine.ino     # C++ boot, worker, registry, navigation
    Display.cpp         # ST7789 native SPI DMA, active-low PWM
    IMU.cpp             # Original IMU calibration/filter/navigation
    Settings.cpp        # NVS, web, local script management
    NetworkCheck.cpp    # HTTP time, DNS, TLS
    OTA.cpp             # Signed streaming OTA + signed script bank sync
    ScriptCatalog.h     # Bounded dynamic registry and API version
    LuaAnimation.cpp    # VM lifecycle, bounded allocator, binding, snapshot
    LuaRender.h         # Native 80x60 rasterizer, depth, glyph, camera, light
    LuaScene.h          # Retained nodes, affine hierarchy, particles, noise
    EmbeddedScripts.h   # generated from Lua
    src/lua/            # generated official Lua source; prepare first
  animations/          # editable Lua scripts / remote catalog input
  embedded_fallback/   # embedded recovery originals if remote file is removed
  legacy_native/       # v0.74 C++ animation archive; NOT compiled
  tests/host/          # desktop integration tests and mocked HAL
  scripts/             # Lua preparation, host tests, existing OTA scripts
  docs/                # API, validation and history
```

Lua VM 單實例、場景切換釋放；allocator 上限 72 KiB（不含原生場景與系統開銷），每次 update 最多約 300k Lua 指令、160 ms 檢查點及最多 5,000 次 native call；限制 320 個 overlay glyph、8,500 個候選三角形、180,000 個 raster/rect cell tests、96 nodes、4 emitters × 128 particles。init 的 800 ms / 600k 指令 / 8,000 native call 預算只用於建立持久資料。更新慢幀保留完整畫面，最多重試三次後換來源；無可用來源時切換場景。這是防失控的檢查點上限，不是 hard real-time 或安全 sandbox 保證。禁止 io/os/debug/package/coroutine、動態 load 及 catch timeout 的 pcall/xpcall。Lua 只可用 engine API 及受限的 base/math/table。2D 按需配置 glyph buffer，3D 按需配置 grid/Z-buffer；維持原本雙核心更新、immutable snapshot 和 16-row DMA strip，無全屏 RGB565 framebuffer。3D 80×60，每格 3×4 LCD pixels；2D 維持可變大小字元及稜鏡鏡像。

五個動畫保留原主題並重新製作：Rain、Aquarium（魚、食物、成長、氣泡、植物、傾斜）、Christmas（生長、雪地、禮物、旋轉、金色彗星）、Snow Globe（雪景小屋、雪人、玻璃輪廓、底座、旋轉）、Santa Sleigh（三隻馴鹿、雪橇、禮物、月亮、星空、視差雪山村莊）。HD 版以 v0.74 原有數值、形狀、時序及行為作為基準。聖誕樹 48 段/12 層表面、475 裝飾點、240 雪地點、288 彗星路徑點；水族箱恢復 16–22 秒餵食、非線性膨脹、頭部膠囊碰撞與傾斜物理；雪橇與雪景球恢復細節。共用渲染器的陰影、取樣與隨機序列不會逐幀完全相同；實機視覺驗收尚未做。原作已備份。

## 測試與發布

`docs/LUA_API.md` 提供 API；`docs/VALIDATION.md` 記錄驗收事項。CI 保留 Lua 準備、host regression、簽章目錄 host 交易測試、PICO-D4 編譯及 OTA slot 容量檢查；純動畫更新走獨立工作流程。低 heap 時在 Wi-Fi 連上後、TLS 前暫停並釋放場景，避免無 PSRAM 造成記憶體不足；Wi-Fi 連線失敗仍繼續播放。`release.yml` 已恢復 tag 觸發發布，簽章、安全驗證與分區不變。

版本映射：`build = major * 100 + minor`，minor 為 0–99。例如 0.74 = 74、1.0 = 100、1.1 = 101。新版 OTA 同時接受歷史 0.x 及 1.x 索引。舊版 0.74 只接受 `0.N`，不能直接辨識 1.0 的簽章索引；請先透過 USB 安裝 1.0，再發布 v1.0 tag。若需讓未升級裝置也能無線遷移，須先發布具新版解析器的 0.75 過渡版本並確保所有裝置已安裝。

通過實機及容量測試後，再提交及發布。版本仍為 v1.0 / build 100；若已存在 v1.0 release/tag，不得重發同號，另升版後才發布。API 4 新腳本必須先裝此版引擎。不得覆蓋既有簽章索引、金鑰或已發布版本。

## Phase 1 R3

See [docs/PHASE1_R3.md](docs/PHASE1_R3.md) for changes, real-device R2 observations, host tests and remaining acceptance checks. Historical R3 build ID: `phase1-r3`. Current build ID: `phase2.1-r1`; see [docs/PHASE2_1.md](docs/PHASE2_1.md) for recovery behavior and device acceptance.
