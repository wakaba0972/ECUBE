# Phase 1 — phase1-r2 / Engine API 4

此版本以使用者實際燒錄的 HD Optimized（API 3）為基礎，保持 firmware v1.0/build 100，增加唯一 Build ID `phase1-r2`。是完整原始碼測試交付，不是已發布或已燒錄的韌體。

## 共用引擎設計

- 所有動畫共享原生 ASCII raster、投影、幾何細分快取、裁切、LOD、深度測試及雙核心 snapshot。
- Retained primitive group：Lua init 一次建立幾何指令，後續以不同 transform 重播。`node_group` 支援共用資產、父子階層及 visibility，`group_instances` 支援 packed transform 批次，不需為新動畫撰寫 C++ binding。SceneGraph 只有 transform 或 visibility 變動時才重新計算矩陣；子節點隨父節點更新。
- Indexed mesh cache + palette：同一 mesh 多個實例可用不同 palette，頂點每次 draw 只投影一次。曲面 ring/lathe/disc cache 共用。Primitive group 不是所有曲面已三角化的 mesh；仍需每幀 rasterize。
- Native 2D stamp、screen field、heightfield、falling particles、path tail 適用其他動畫；參數由 Lua 提供，不綁定聖誕動畫。
- Lua GC 增量管理、packed userdata、按需分配；沒有任意 Lua 自動合批/自動 mesh 轉換、通用材質 shader、完整 Render Queue 或不限大小的物件池。這些不列為已完成。新 Lua 若持續逐物件呼叫 immediate API，仍有跨語言開銷。
- `examples/retained_orbit.lua` 是獨立範例，不占內建或遠端目錄 slot；可貼至 Web override 測試，或在確認新版引擎後自行移入 animations/ 作為新 ID。

## 主機驗證結果

使用 Linux 系統 Lua 5.4 shared library（64-bit Lua number/integer ABI）、Arduino/SPIFFS/時間 mock；不是 ESP32 的官方 pinned Lua 5.4.9 / 32-bit ABI。C++ host renderer 和 binding 使用交付中的原始碼。正常與 ASan/UBSan 測試均通過（sanitizer 覆蓋重新編譯的 C++，不涵蓋系統 Lua shared library 內部）。`scripts/test_lua_engine.py` 提供在可下載 pinned Lua 原始碼的環境中重做測試的方式；GitHub CI 亦使用該版本。未在本機執行 Arduino CLI（未安裝，且無 ESP32）。

| 場景 | API 3 baseline 最後一幀 native calls | phase1-r2 最後一幀 native calls | 主機時間 baseline → r2（1800 frames） |
|---|---:|---:|---:|
| Santa Sleigh | 1200 | 112 | 1.02 → 0.33 s |
| Snow Globe | 405 | 43 | 0.61 → 0.24 s |
| Christmas | 179 | 107 | 0.45 → 0.47 s |

這是單次主機測試計時與最後一幀計數，不是平均 FPS 或實機保證。Christmas 本次主機時間未改善。5 個內建動畫共 25,200 幀，無 engine-reported dropped frames；另外獨立 Lua 測試驗證直接畫法、retained group、階層 group、batch instance 的相同 snapshot hash，父節點 visibility、錯誤參數、初始化限制及材質。新範例通過腳本驗證。未做完整 baseline 與 r2 所有影格的 pixel-by-pixel 比較，不宣稱畫質完全相同；自適應 LOD 仍可改變細節。原始 80×60 邏輯解析度保持。

- NVS migration/persistence、OTA schedule、API 2→4 signed catalog（OpenSSL 簽章、mock HTTP/FS）、SPIFFS 非空資料保護與明確初始化測試通過。
- 主機 Santa VM peak 71,094 bytes，靠近 73,728 bytes VM 上限；裝置 ABI 不同，必須實測 RAM/heap，不能由主機記憶體值推算 ESP32。
- `PHASE1_*` log 為本版測試輸出；`HOST_*` 為先前 API 3 歷史測試，不是本版結果。
- 分區表和 OTA.cpp 與 API 3 baseline 逐位元相同。無公鑰/私鑰、已簽署目錄或 bin 隨 ZIP 發送。未改 GitHub 或發布 OTA。

## 實機驗收

1. 解壓新資料夾，從原專案複製 `ECUBE_Engine/OtaPublicKey.h`。執行 `python scripts/prepare_lua.py`。保留本機 Git 歷史與簽章目錄，先不要 push main。
2. 使用 ESP32 PICO-D4、core 3.3.12、Minimal SPIFFS、Erase All Flash Disabled。先 Verify，確認 App ≤ 1,966,080 bytes；再 USB 燒錄。
3. Serial 115200 應出現 `Engine build: phase1-r2 | Lua API 4`。確定三個場景載入 built-in 或對應的新腳本（舊 override/遠端來源可能覆蓋）。
4. Santa Sleigh、Snow Globe、Christmas 各至少 90 秒（Christmas 要完整長成），觀察 FPS、displayFPS、update、draw、calls、LOD、dropped、peakVM、heap、retained、ops、screen、particles、primitives、gc、other。目標新幀 FPS ≥30、無持續掉幀、80×60、原版畫質。尚未通過實機目標。
5. 若 SPIFFS 仍有 -10025，先 Retry mount；只有確定不需要舊 SPIFFS 資料才明確確認 Initialize。不能把格式化當成 FPS 修復。先 USB 驗收後才發布 API 4 catalog（舊 API 3 firmware 不接受 API 4）。
