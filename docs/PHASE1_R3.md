# Phase 1 R3 — firmware 1.0 / API 4

R2 real-device logs: Rain 35.38–35.72 FPS; Santa Sleigh 33.60 FPS; Snow Globe 37.04 FPS; Christmas fully grown 27.78–27.95 FPS (update 32.67–33.10 ms). No engine-reported dropped frames in provided profile samples. No complete Aquarium or long-duration acceptance logs supplied. R3 targets the remaining Christmas gap without changing the geometry, particle count, materials, timing, resolution, OTA, API version, storage policy or partition layout.

- Shared C++ raster: single-cell bounding boxes use the same edge test and exact depth expression as R2, but avoid division for uncovered centers and unnecessary interpolation increments. All scripts using triangle/mesh/parametric rasterization automatically benefit. Triangle/cell accounting is unchanged.
- Christmas script: keep hot snow positions in three small Lua arrays rather than repeated packed-buffer metamethod calls; speed and phase remain in a packed buffer to constrain VM usage. Compute reveal and wind once per frame; preserve random calls, particles, glyphs, colors, speed and respawn rules. This is a script-level optimization using existing API 4, not a Christmas-specific C++ binding. Host Lua uses double precision, so changing position storage from float to Lua number may cause small numerical differences on host; no full animated visual equivalence claimed.
- Build ID `phase1-r3`; version/build 1.0/100 unchanged. No new APIs or remote publishing. Existing signed/override script priority is unchanged, so test built-in Christmas to exercise the change.

## Host checks

Same g++ -O2, Linux system Lua 5.4 shared library (64-bit numbers), Arduino/FS/time mocks as R2, with local test-only ABI declarations. R2 Christmas 1800 frames 0.44 s; R3 0.37 s (single runs, not an ESP32 FPS forecast). R3 host VM peak 71,790 bytes vs R2 68,656 bytes, below 73,728-byte cap but limited headroom on host; ESP32 uses 32-bit Lua numbers and must be measured separately. Five built-ins 25,200 frames, no engine-reported dropped frames. ASan/UBSan host engine test passed, excluding shared Lua library internals. Exact raster cell glyph, RGB565, depth and counter comparison on 20,000 seeded synthetic triangles against R2 passed; not an exhaustive proof or real-device visual comparison. Reproduce with `python scripts/test_raster_equivalence.py <unpacked-R2-ECUBE-directory>`.

No Arduino CLI or ESP32 available here. Firmware compilation, real-device FPS and memory, and 24h stability remain unverified. No GitHub changes. Install from fresh directory with existing OtaPublicKey.h, run prepare_lua.py, verify size and USB flash with PICO-D4 / Minimal SPIFFS / erase disabled. Test Christmas at least 90 seconds, especially full tree and sweep phase; check Santa/Snow Globe for regression. Serial build ID must be phase1-r3.

## Script storage

R2 boot warning remains independent of FPS. Prior logs showed SPIFFS -10025 and a nonblank partition. Retry mount first in Web → Lua scripts. Explicitly Initialize script storage only if no needed data in SPIFFS; this may erase stored overrides/catalog/scripts, not NVS. Do not erase all flash. R3 intentionally does not auto-format nonblank storage.
