# AGENTS.md — ECUBE Engine

## 1. Project and working rules

ECUBE is a standalone ESP32 procedural-art display intended as a gift. Prioritize visual quality, smooth animation, reliable offline operation, low heat, and safe remote firmware maintenance. The device must remain usable without Internet access. The upstream repository is `wakaba0972/ECUBE` (GitHub, branch `main`). This is ECUBE v1.0, a C++/Lua engine in the original repository; validate before pushing a release tag.

- Communicate with the user in Traditional Chinese; use English for code identifiers, comments and commit messages unless existing conventions dictate otherwise.
- Read the current source, `README.md`, `NETWORK_HISTORY.md`, sketch README, `Version.h`, and relevant workflows before changing code. The inner README and network history describe earlier versions, not necessarily current behavior. Treat the checked-out code as authoritative.
- Start with `git status --short` and inspect existing changes. Preserve user edits, generated public keys, signed catalogs, and unrelated files. Do not reset, force-push, rewrite history, delete tags, or overwrite releases without explicit authorization.
- Make focused changes; preserve existing visual behavior and hardware compatibility unless the task explicitly changes them. Do not reintroduce removed animations (SmoothLife, Boids) unasked.
- Implement requested changes rather than only proposing them. Run available checks and report exactly what passed, what could not be tested, and what requires hardware verification. Never claim a successful build, upload, OTA or FPS measurement without evidence.
- Do not automatically commit, push, publish a release, flash hardware, or change production settings unless explicitly requested. A local development build must not trigger OTA deployment.

## 2. Hardware and toolchain

| Item | Target |
| --- | --- |
| MCU | Classic ESP32-PICO-D4, dual core, up to 240 MHz |
| Flash | 4 MiB; no PSRAM |
| Display | ST7789, 240 × 240, RGB565, viewed through a prism |
| SPI | Native ESP-IDF SPI3_HOST, 40 MHz, mode 3, DMA; no CS pin |
| Display pins | MOSI 23, SCLK 18, DC 2, RST 4; MISO unused by display driver |
| Backlight | GPIO 5, active LOW; LEDC 5 kHz / 8-bit PWM |
| IMU | MPU6050, I2C SDA 32 / SCL 33, address 0x68 |
| Wi-Fi | 2.4 GHz only |
| Toolchain | Arduino-ESP32 3.3.12; tested device reported ESP-IDF v5.5.5 |
| Serial | 115200 baud; `n` next / `p` previous scene |

Do not switch to ESP32-S3, require PSRAM, raise SPI to 80 MHz, change pin mapping, replace the native driver with a display library, or migrate to another toolchain without a demonstrated need and user approval. Arduino IDE, Arduino CLI and VS Code are valid development frontends; keep CLI/CI builds equivalent. Use Arduino-ESP32 3.x APIs (not legacy LEDC calls). No new third-party libraries unless necessary; document and pin any dependencies.

## 3. Repository map

| Path | Responsibility |
| --- | --- |
| `ECUBE_Engine/ECUBE_Engine.ino` | Boot sequence, scene registry, scheduling, worker, navigation, FPS logs |
| `ECUBE_Engine/Animation.h` | Animation interface, screen dimensions, factories, shared IMU interface |
| `ECUBE_Engine/Config.h` | Hardware-dependent axes, navigation and timing constants |
| `ECUBE_Engine/Display.cpp` | ST7789 commands, SPI DMA, backlight PWM |
| `animations/*.lua`, `ECUBE_Engine/LuaAnimation.cpp`, `LuaRender.h`, `LuaScene.h`, `IMU.cpp` | Lua animation logic, native runtime/raster/scene graph, shared IMU; old native scenes under `legacy_native/` are not compiled |
| `ECUBE_Engine/{Font,SmoothGlyph,SmoothGlyphData}.h` | Glyph rendering, embedded font data, optical mirror support |
| `ECUBE_Engine/Settings.cpp`, `.h` | NVS, system settings, Web UI, AP/STA lifecycle, boot display, firmware UI |
| `ECUBE_Engine/NetworkCheck.cpp`, `.h` | Wi-Fi diagnostics, DNS, clock bootstrap, verified HTTPS |
| `ECUBE_Engine/HttpDate.h`, `GitHubRoots.h` | HTTP date parser, PEM trust fallback |
| `ECUBE_Engine/OTA.cpp`, `.h` | Signed catalog, compatible releases, streaming installation, progress |
| `ECUBE_Engine/Version.h`, `OtaPublicKey.h` | Firmware identity and provisioned public signing key |
| `ECUBE_Engine/partitions.csv` | Fixed OTA-compatible flash layout |
| `.github/workflows/{build,release}.yml` | CI compilation and signed release publication |
| `scripts/{setup_key,release_catalog}.py` | Key provisioning and signed catalog generation |
| `ota/{latest,versions}.json` | Generated signed release indexes; may be absent before first release |

## 4. Animation and rendering invariants

The interface is `begin()`, `update(float dt)`, `snapshot()`, `renderStrip(uint16_t* out, int y)`. The worker updates simulation state while the main loop renders an immutable snapshot; synchronization uses FreeRTOS semaphores. Snapshot only after update and DMA are complete. Scene destruction/replacement must happen when the worker and display no longer reference it. The main loop owns display and IMU I/O. Do not introduce unsynchronized shared mutable state.

- Render 16-row strips using two internal DMA-capable buffers (7,680 bytes each); host RGB565 is byte-swapped by the display driver. Never reuse a buffer or transaction before DMA completes. Avoid full-screen buffers (one RGB565 frame costs 115,200 bytes), large stack arrays and per-frame heap allocations.
- Allocate only the active scene's simulation resources; clean up allocations on failure and destruction. Keep large immutable tables in flash. Monitor free heap AND largest internal free block, not just aggregate RAM.
- Maintain prism mirror compensation, antialiased glyphs, legible text and black backgrounds where intended. Avoid double mirroring. Preserve time-based motion using `dt` across CPU/FPS modes.
- Default display order: ASCII Rain, Wi-Fi Settings (fixed physical page 2), ASCII Aquarium V2, ASCII Christmas, ASCII Snow Globe, ASCII Santa Sleigh. Five embedded animation scenes plus settings, up to five signed dynamic extra pages. Internal registry IDs differ from user-facing positions; keep stable IDs and migrate NVS if necessary. Signed catalog controls remote page membership; dynamic order/visibility/default is independently persisted by ID. Wi-Fi remains page 2; built-in Rain remains an emergency fallback.
- Aquarium: preserve ASCII fish, food pursuit, growth, fainting/shrinking/sinking/recovery cycle, floating text, bubbles, and two swaying plants. Food interval is randomized 16–22 s. Keep existing motion/shape tuning unless requested. Aquarium tilt uses YZ plane, sign -1; navigation uses independent XZ pitch, sign +1 with positive pitch selecting previous. Startup IMU calibration is shared, upright device expected; complementary filter tau 0.065 s. Navigation requires 35° pitch for 1.5 s, repeats while held, and cancels when roll exceeds 15°.
- Preserve Linux-style boot status followed by centered `ECUBE` / `by  rika2045p` typewriter and 2.2 s smooth fade-out. Boot status must report actual results, not fake success. Settings screen uses large readable text and redraws only on change.
- Performance mode: 240 MHz; no extra FPS cap. Low Heat: 160 MHz, 24 FPS cap with yielding. Settings AP uses temporary 80 MHz; restore selected mode on exit. Brightness 0–100%, active-low PWM; preserve visible recovery settings screen at 15% when brightness is zero. Save settings to NVS. Keep power and brightness independent of simulation rules.

## 5. Network and Web UI

Normal animation playback has Wi-Fi off except during scheduled OTA checks. Always check on boot with saved router credentials, then at Taiwan 00:00; retry once at 00:05 on failure. Without a usable clock use a five-minute boot retry and 24-hour cycles with one retry until synchronized. Failure must fall through to animations. Preserve frame-boundary scene release on firmware/script updates, or after successful Wi-Fi connection if available heap is too low for TLS. Wi-Fi connection failure never stops playback. On entering physical settings page, wait 3 s before starting AP+STA. AP `ECUBE`, IP `192.168.4.1`; use WPA2. v0.65 uses a per-session password, v0.66 package uses a fixed 8-digit password; latest user preference is a short fixed numeric password rather than rotating credentials. Preserve the checked-out policy unless requested to change it. Do not silently open the AP or expose firmware management to the router LAN. A fixed short password is a convenience/security tradeoff, not strong authentication.

- Start AP/WebServer independently of STA success. STA connection is nonblocking for Web access, timeout 15 s. Scan/reconnect/probe jobs must not race OTA, settings writes or radio shutdown. AP+STA shares a channel; tolerate transient phone disconnection. No NAT or Internet forwarding is required.
- After AP starts, exit automatically after 30 s without connected clients; reset idle timer on disconnect as appropriate. AP error screen exits after 2 s. Pause idle timeout and scene navigation during network jobs/OTA; stop AP/STA and server on exit. Avoid busy loops and stale task handles.
- Maintain four dark, responsive, offline-capable Web tabs: Animation Pages (`/`), System Settings (current route `/wifi`), Firmware (`/firmware`), Lua (`/scripts`). No external CDN, fonts or frontend framework. Preserve AP-only authorization, POST form token, HTML escaping, bounded inputs, and existing API contracts. Never expose saved router passwords in logs or HTML. Keep local settings usable even when Internet is unavailable.
- NVS namespace `ecube`, current config `cfg8` (migrates cfg1–cfg7), legacy `ota_auto` ignored, DNS and clock keys. Independent router credentials use fixed `ecube-net/wifi1` (102-byte CRC32 record); an empty SSID is authoritative. Preserve legacy fallback and verify both settings records before installing OTA. Preserve migrations, stable schema, and downgrade compatibility. Do not erase NVS or write it every frame/poll.

### Network regressions to avoid

Real device testing found several separate failures. Do not undo the corresponding fixes:

1. Brownout at `WiFi.mode()` was resolved by changing the power supply. Retain stable supply requirement, temporary backlight/power reduction, and brownout/watchdog protection. Do not disable either detector to hide failures.
2. Windows hotspot must be 2.4 GHz. STA association/IP alone is not Internet reachability. Log disconnect reason, gateway, DNS and RSSI without credentials.
3. Campus network blocks NTP in the tested environment. Try HTTP Date first on each connected check (Google/Cloudflare, no redirect required), then running time, brief NTP (3 s) and saved time reference as needed; browser sync also supported. HTTP/browser/saved time is approximate, not an authenticated trust source. Verified HTTPS Date can refresh the clock. Never make successful NTP a boot prerequisite.
4. Device received DNS1/DNS2 = 0.0.0.0. Use STA default route, require `hostByName` return **1 AND a valid IP**; negative error values are not success. Preserve DHCP-only, manual and default DHCP+Google fallback (8.8.8.8 / 8.8.4.4). Do not hardcode campus DNS or CDN IPs into production requests.
5. Custom CA binary failed with `ESP_ERR_INVALID_ARG`. v0.64 verified all three GitHub hosts using `esp_http_client` + SDK built-in CA bundle on IDF 5.5.5. Preserve verified TLS, hostname checks and existing PEM diagnostic fallback. Do not use `setInsecure()`, disable certificate checks, or revive hand-built CA binary formats.

## 6. Flash and OTA — security-critical

The partition table is already verified on hardware. Keep `partitions.csv` unchanged unless explicitly planning a USB migration:

| Region | Offset | Size |
| --- | --- | --- |
| NVS | 0x9000 | 0x5000 |
| OTA data | 0xe000 | 0x2000 |
| app0 | 0x10000 | 0x1e0000 |
| app1 | 0x1f0000 | 0x1e0000 |
| SPIFFS | 0x3d0000 | 0x20000 |
| Core dump | 0x3f0000 | 0x10000 |

Each app slot is 1,966,080 bytes (1,920 KiB). Build for 4 MB / Minimal SPIFFS with OTA, not Huge APP. OTA distributes only `ECUBE_Engine.ino.bin` renamed `firmware.bin`; never flash a merged image, bootloader, partition table, or arbitrary URL over OTA. Check binary file size against actual inactive slot capacity.

- Current protocol: hardware `ECUBE-PICO-D4`, partition `ecube-ota-v1`, protocol 1. Installable builds start at 65. `Version.h` uses major.minor, build = major * 100 + minor (minor 0–99); tag v<major>.<minor>. Legacy clients require USB or a compatible 0.x bridge before 1.x publication. Release builds monotonically increase. Do not automatically bump versions for every edit; coordinate release versions with user.
- Device uses signed `ota/versions.json` as authoritative list and latest release (up to 20 entries); `latest.json` is also generated and used in connectivity probing. Do not switch to unauthenticated GitHub REST calls (shared-IP rate limits were observed). Verified HTTP 404 means endpoint/TLS reachable, NOT a successful catalog fetch or update.
- Catalog envelope contains exact JSON `payload` string and hex ECDSA P-256 signature over its UTF-8 bytes. Validate signature before trusting content, protocol/hardware/partition/version/build/size/digest, count and input limits (16 KiB catalog). Preserve payload encoding across Python and ESP32 implementations. Only the latest signed compatible release may be installed.
- Download over verified HTTPS from expected GitHub repo/release hosts, including allowlisted HTTPS asset redirects. Stream in bounded 4 KiB chunks to inactive app slot, validate exact size and SHA-256, call `esp_ota_end` to validate image, then select boot partition and restart. On errors abort and leave current app selected. Do not buffer the entire BIN in RAM. Keep UI/worker state consistent and prevent concurrent installations, network shutdown or scene switching during writes.
- Automatic updates are mandatory and only upgrade to the newest signed compatible build greater than the running build. Firmware page exposes only Update to Latest; reject explicit build selection and remove legacy preference routes. Preserve NVS and existing credentials.
- Download-failure safety is NOT automatic rollback after successful installation. Bootloader rollback/health checks, retry-loop prevention, catalog freshness/anti-replay policy and recovery testing remain areas requiring verification/implementation. Do not claim secure boot or hardware-enforced anti-rollback. Do not burn eFuses or alter bootloader security settings without explicit approval and a tested recovery plan.

### Signing keys and releases

- Private key is provisioned once, outside repository, typically `$HOME/ecube-ota-private.pem`. Never read/print it into agent output, commit it, copy it into artifacts, rotate it casually, or request its contents in chat. Only the public key header is tracked. Preserve existing provisioned `OtaPublicKey.h` when importing ZIP versions; do not replace it with an empty template. Missing key must fail closed.
- GitHub Actions secret: `ECUBE_OTA_SIGNING_KEY`. The private key must correspond to both tagged and `main` public key headers and the key already flashed on devices. The user manages the secret; do not fetch or expose it.
- Known v0.65 release failure: `Signing key must match both tagged and main public key headers`. Observed Windows-generated PEM contained extra blank lines; `release_catalog.py` compares raw PEM text. Fix robustly when working on this area: normalize LF in `setup_key.py`, extract and parse PEM, compare canonical DER public keys (not whitespace-sensitive strings), add tests for CRLF/blank lines and mismatched keys. Preserve cryptographic verification; do not bypass key equality checks. Do not regenerate the user's key as a formatting fix.
- `build.yml` runs compile CI on main pushes; `release.yml` runs on pushed version tags and publishes binary/manifest before updating signed indexes on main. Keep generated catalogs, preserve existing history, and use fast-forward Git updates. A failed unpublished tag can be repaired only with user authorization; never replace an installed/published release in place. Release secret use and workflow changes need careful review.
- Follow existing licenses (glyph assets, TFT_eSPI notices, CA provenance); review any upstream GPL-derived code obligations before distributing. Do not remove attribution or assume all code is independently licensed.

## 7. Build and test

Run from repository root. Match the existing CI FQBN and pinned core; use existing Arduino CLI installation when available. Example PowerShell commands:

```powershell
arduino-cli version
arduino-cli core list
arduino-cli core update-index --additional-urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli core install esp32:esp32@3.3.12 --additional-urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli compile --fqbn esp32:esp32:esp32:PartitionScheme=min_spiffs --output-dir build ECUBE_Engine
(Get-Item build/ECUBE_Engine.ino.bin).Length
```

CI uses the same compile command and enforces <= 1966080 bytes. Also run `git diff --check`, relevant script/unit tests and `python -m py_compile scripts/setup_key.py scripts/release_catalog.py` when modifying Python. Use temporary test keys outside repo for signing tests, never production secrets. Check current code/tool availability before assuming these commands succeed. Upload/monitor examples, only with user authorization and correct detected COM port:

```powershell
arduino-cli board list
arduino-cli upload -p COM4 --fqbn esp32:esp32:esp32:PartitionScheme=min_spiffs --input-dir build ECUBE_Engine
arduino-cli monitor -p COM4 --config baudrate=115200
```

Close other serial monitors before upload; COM4 is historical and may change. Do not erase all flash. Initial provisioning or partition migration requires USB, not OTA.

### Verification checklist (choose relevant cases)

- Compile cleanly using pinned core; report binary size/slot headroom and static RAM. Check changed sources for allocation failure paths and bounds.
- Real hardware: boot version/reset reason, SPI/IMU readiness, all five animations, visual mirroring, scene reordering/default, tilt directions, serial navigation, power/brightness persistence. Check 0% recovery and AP idle timeout. Measure FPS/update/draw/heap/largest free block.
- Network: valid/invalid Wi-Fi credentials, no Internet, DNS fallback, NTP-blocked HTTP time, verified HTTPS, missing index, STA/AP channel change, repeated settings entry/exit. No brownout or stuck boot.
- OTA: valid signed catalog; wrong key, modified payload, wrong SHA-256/size/hardware, invalid redirect, empty/oversized index, truncated download, unavailable release. Verify rejected updates leave running firmware selected. Test actual upgrade and rejection of manual downgrade; confirm settings survive. Test interruption using stable bench setup with USB recovery available. Do not perform production release solely to test code.
- Report rollback status honestly. Before gifting, verify recovery after failed transfer and after a bad installed image separately. Keep a known-good USB image and public key backup.

## 8. Current handoff status

This file was prepared from the v0.65/v0.66 packaged source and the user's observed logs. v0.65 boot, DNS fallback, HTTP time, verified GitHub HTTPS and absent-catalog handling were observed working; signed OTA round trips and NVS retention with PICO-D4 builds were demonstrated in v0.72→v0.73; v1.0 hardware validation is still pending. The most recent release issue was public-key matching / PEM formatting. Check actual repository HEAD and Actions results before assuming it is fixed. The user reported using v0.65, while v0.66 was packaged with a fixed numeric AP password; do not assume v0.66 was deployed. Prioritize reliable signed publication and OTA validation before adding unrelated features.

When completing a task, summarize in Traditional Chinese: what changed, files affected, checks actually run, observed limitations, and any exact commands the user must execute. Keep guidance practical and avoid unnecessary architecture rewrites.


## v1.0 Lua engine constraints

- Edit `animations/*.lua` for built-ins; regenerate via `python scripts/prepare_lua.py --embed-only`. Run full preparation once to install pinned Lua 5.4.9 core from the verified official archive. Never compile the host ABI stubs into Arduino.
- Lua animation logic must not call per-scene native animation implementations. Shared native rendering primitives, scene graph, particles, noise, collisions and glyphs are the engine API. Keep the five stable scene IDs/NVS cfg8; append signed dynamic IDs via ScriptCatalog and persist extra preferences separately. Preserve original source only in `legacy_native/`.
- One VM, 72 KiB allocation cap, bounded instructions/checkpoints/draw calls, no unsafe standard libraries. Avoid VM access from display core. No filesystem operations on simulation frames. Lazy native allocation must never invalidate the immutable snapshot while DMA reads it. Keep 80×60 cell raster and mirrored 240×240 strip output.
- Web script overrides are bounded, local-only, and require existing POST token; write then read back and preserve backup during replacement. SPIFFS never auto-formats at boot. SD support is opt-in with verified pins on HSPI; no guessed wiring. See `docs/LUA_API.md`.
- Release workflow is tag-triggered; do not push release tags until compile, size and hardware tests pass and user authorizes publication.

- Lua script distribution is independent of firmware OTA. `animations.yml` signs `ota/animations.json` with the existing key; downloads are pinned to immutable commits, SHA-256 validated, staged in the inactive SPIFFS bank, and published manifest-last. Never commit key material or overwrite already released firmware/catalog history. Engine API 4, compatible with API 2–4 catalogs, max 10 entries/5 extra/8 KiB per script/40 KiB total. Do not remove `embedded_fallback` recovery files. Test with `scripts/test_script_catalog.py` on Linux. No PSRAM assumption.

- Keep animation logic in Lua. Persistent indexed meshes and point clouds are generic API 3 userdata; allocate in init and reuse. Preserve 80x60 resolution and full requested geometry by default; LOD only affects sub-cell tessellation under sustained load. Do not disable execution limits to hide overruns. A dropped frame must not replace the last good snapshot; exhausted sources request a safe scene change.
- SPIFFS recovery must validate partition offset 0x3d0000/size 0x20000. Auto-format only a fully erased partition; require explicit confirmation for nonblank storage. No NVS erase, no partition table changes.

## Phase 1 generic animation contract

Use `docs/LUA_API.md` API 4 and `examples/retained_orbit.lua`. Prefer reusable group_record / node_group / group_instances, indexed meshes, palettes and particle batches in init. Never add native functions named for a specific animation. Keep examples outside animations/ so they do not consume signed catalog slots. Compare visual output and track frame readiness, native calls, VM peak and heap on the device; host timings are not ESP32 FPS.

## Phase 1 R3

See `docs/PHASE1_R3.md`. Shared raster one-cell fast path must preserve edge/depth/counter equivalence. Keep API 4 and avoid animation-specific native bindings.

## Phase 2.1 — distribution and failure recovery

- Current test build `phase2.1-r1`, firmware 1.0/100 and Lua API 4 unchanged. Use `docs/PHASE2_1.md` for exact recovery semantics and test procedure. Do not start a firmware release or push Lua assets without explicit permission.
- Keep one prior local override (`.bak`) and retain a rejected local file as `.bad` when possible. Validate init plus eight ordinary update frames; delayed errors must still be contained at runtime. Failed signed content is quarantined by digest in small SPIFFS records; identical source in either loaded bank cannot serve as its own fallback. Reject older catalog revisions and preserve the previous bank when staging a correction to a quarantined active bank. The worker may only read/write script storage when the network owner is not writing; the existing prepare/join handshake must precede staging.
- A successful source fallback is not a firmware rollback, and host-mocked storage failures are not physical power-loss proof. Do not claim 24h stability, device FPS, actual GitHub delivery or flash-size validation without measurements. Do not change the 80x60 renderer, partition table, NVS schema, Wi-Fi playback policy, public key or existing scripts for this stage.
- `examples/remote_sync_probe.lua` is intentionally outside `animations/`; it can be copied into the release directory for an authorized manual add/change/delete test. PC preview is out of scope.
