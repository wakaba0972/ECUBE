# v1.0 HD Performance validation

This release is based on `ECUBE_v1.0_HD_complete.zip`. See `OPTIMIZATION.md` for current measured host results and hardware limitations. The previous HD validation notes below are historical, not evidence that the current firmware was flashed.

# v1.0 HD validation

## Actually executed in delivery environment

- Local original `ECUBE_v1.0.zip` and `ECUBE_v0.74_OTA_test.zip` inspected. No GitHub remote changes. Version remains 1.0/100. Existing PICO-D4 compile selection, NVS cfg8/wifi1, partition table and streaming firmware verification retained. Added independent script catalog and extra ID preferences.
- Host GCC C++11 with AddressSanitizer and UndefinedBehaviorSanitizer, installed desktop Lua 5.4 shared library. Test-only matching ABI declarations supplied outside the project because development headers and pinned source were unavailable. Five Lua scenes executed 25,200 frames (Aquarium 18,000 / 600 s). Checked nonblank output, API calls, immutable snapshot, invalid script/timeout/allocation errors, dynamic registry mock, previous signed fallback, packed-buffer bounds. The installed desktop Lua uses its normal 64-bit number ABI; the official pinned 32-bit source path was NOT tested in this environment.
- `scripts/test_script_catalog.py`: production C++ catalog parser and staging code extracted from OTA.cpp, real ECDSA/SHA-256 via OpenSSL and cJSON, mock HTTP and in-memory filesystem. Tested three signed revisions, added and removed extra page, reused unchanged asset, corrupted download, invalid signature, replay rejection, last valid bank selection. This is not the ESP32 TLS/mbedTLS/SPIFFS driver test.
- `scripts/test_nvs_settings.py`: original NVS settings/migration host tests passed; new extra page preferences require device/web verification.
- `scripts/test_ota_schedule.cpp`: existing schedule regression passed.
- Actual host rendering preview produced by the new scripts/native rasterizer and mirrored to the prism viewing orientation. It is not a photograph or proof of frame rate on ESP32. Original models and visual details were ported, but not pixel-identical; no quantitative visual parity claim.

## Blockers and hardware acceptance

The delivery environment has no Arduino CLI or ESP32 toolchain; Lua official archive download failed (DNS/network). Run `python scripts/prepare_lua.py` on the user's computer or CI; it verifies the pinned source and sets LUA_32BITS=1 in the common header, even on cache hits. The complete firmware binary, exact flash size, real FPS and RAM usage are not verified. Never enlarge partition or enable PSRAM as a workaround.

1. Build using Core 3.3.12, PICO-D4, min_spiffs; binary <= 1,966,080 B. USB flash with erase-all disabled. Retain existing public key and signed OTA indices. Do not push a release tag until passed.
2. Compare five animations on actual prism, including growth, ornament/sweep, fish eating/fall, globe rotation, and running reindeer. Observe heap, FPS, Lua errors. Check tilt direction. If a callback budget fails on device, optimize before publication.
3. Web: initialize blank SPIFFS only or explicitly confirm format after backup. Save, edit, run, remove script overrides; check diagnostics and extra page order/hide/default across reboot.
4. Publish script catalog in isolated test conditions; test boot/manual/midnight sync, new script without firmware reboot, change/delete, wrong signature, incompatible engine API, failure during transfer, full filesystem, and recovery. Test actual power loss on a spare device; mocked transaction tests do not prove SPIFFS crash consistency.
5. Test v1.x firmware OTA both directions with actual NVS and SPIFFS persistence; older 0.74 parser needs USB migration or a bridge release. Preserve key, partition and history. No v1.0 release was made here.
6. SD remains disabled until verified hardware wiring; code path not tested on actual SD. Dynamic download pages are bounded and appended after built-ins, with separate ordering/default/hide settings.
