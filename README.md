# ECUBE Engine v0.82 — OTA verification

Target: ESP32-PICO-D4 / 4 MiB Flash, Arduino ESP32 3.3.12, 2 x 1,966,080-byte app slots. Existing animations, clock fallback, DNS policy, NVS configuration, and official SDK CA bundle preserved. No external library installation expected. ESP32 compile and hardware testing are still required.

## 1. Provision a signing key BEFORE USB flashing

From repository root, using Python 3 and OpenSSL (available with Git for Windows Git Bash or WSL), run in PowerShell (with openssl on PATH):

```powershell
python scripts/setup_key.py "$HOME/ecube-ota-private.pem"
```

This creates an EC P-256 private key outside the project, or reuses that key if it already exists, and generates `ECUBE_Engine/OtaPublicKey.h`. Back up the private key securely; never commit it or share it. Do not generate a different key for each release. Without a key, OTA installation fails closed; v0.65 still works as a connectivity diagnostic.

At GitHub `wakaba0972/ECUBE`: Settings > Secrets and variables > Actions > New repository secret; name `ECUBE_OTA_SIGNING_KEY`; value the complete private PEM contents. With GitHub CLI installed and authenticated, the equivalent is:

```powershell
Get-Content -Raw "$HOME/ecube-ota-private.pem" | gh secret set ECUBE_OTA_SIGNING_KEY --repo wakaba0972/ECUBE
```

Restrict who can push tags or modify workflows, enable account 2FA, review public source and all included licenses before upload. Any actor with the private key or permission to execute arbitrary workflow code with that secret may sign firmware. The included application-level verification is not hardware secure boot. Do not commit Wi-Fi credentials.

## 2. Upload source and run CI before installing

If the remote is empty, initialize Git from this directory (not the inner Arduino sketch folder):

```powershell
git init
git add .
git commit -m "ECUBE v0.66 signed OTA preview"
git branch -M main
git remote add origin https://github.com/wakaba0972/ECUBE.git
git push -u origin main
```

If remote already has commits, clone it and copy the source into that working tree, preserving `.git` and existing `ota` catalogs. Do not force-push. Confirm `ECUBE firmware build` succeeds in Actions. It compiles with 3.3.12 and verifies binary size <= 1966080. Download artifacts or compile the exact same keyed source in Arduino IDE. Choose 4 MB Flash / Minimal SPIFFS with OTA, erase-all disabled; USB upload once. Use stable power. v0.64 already has the expected partition table. No OTA scheme changes are needed.

## 3. Web management

Exit the running app by tilting forward for 0.4 s, choose WiFi Settings in Cover Flow, then tilt backward for 0.4 s to open it. Wait 3 seconds. NEW: the `ECUBE` AP is WPA2-protected with the fixed eight-digit password `12345678` displayed on the third line. The IP remains 192.168.4.1; ignore any saved open-network profile and reconnect. This fixed password is a convenience measure, not a strong secret (it is public in source); nearby users who know it can access local settings. Router credentials remain in NVS. Firmware tab shows current/latest signed version, status and progress, with only **Update to Latest** (a fresh check and installation if newer). Historical selection, downgrade, and auto-update preferences are removed; an existing `ota_auto=false` is ignored. The button remains available after an up-to-date check because a new release may appear later. AP and directly connected router-subnet access are allowed without a Web password; POST form token, AP+STA and tilt/idle locking remain in place. After installation the device restarts.

Automatic checks run on every boot and at Taiwan midnight (UTC+8). If the midnight check fails, retry once at 00:05, then wait until the next midnight. A failed boot check also gets one retry five minutes after completion, unless the regular midnight check or its 00:05 retry comes first. Each connection attempt uses saved router credentials and a 15 s connection timeout. HTTP Date is attempted on every connected check, with running time/NTP/saved time as TLS bootstrap fallbacks; verified HTTPS Date refreshes the clock. With no usable clock, retry once five minutes after the boot check starts, then every 24 hours with a single five-minute retry until synchronized. No saved SSID means no network attempt. Busy network/Web jobs defer scheduled checks until safe. During scheduled checks, animations keep rendering; once a newer signed release is confirmed, the loop frees the active animation at a frame boundary and displays OTA progress. A failed installation recreates the scene (its simulation state restarts). Wi-Fi is turned off after standalone checks; active settings AP is retained. Manual checks do not consume the daily retry allowance. Serial logs show the next Taiwan deadline or relative uptime.

## 4. Publish first release after successful USB test

```powershell
git tag v0.66
git push origin v0.66
```

The tag must match `ECUBE_VERSION` and `ECUBE_BUILD` in `Version.h`. Release workflow builds the tagged commit, validates the key against tagged and main public-key headers, verifies prior index, signs the bounded catalog, publishes `firmware.bin` and signed `manifest.json`, then commits signed `ota/latest.json` and `ota/versions.json` to main. It does not publish untagged development builds. If main is protected, allow the appropriate workflow write or publish the generated index via your reviewed process. If index push fails after the release is created, recover via a reviewed commit of the generated signed index or a NEW release; do not overwrite a released tag. GitHub Raw caching can delay visibility. Keep release tags/assets immutable. Current firmware uses `versions.json` as the single source of truth for the latest eligible version. No GitHub REST API request from the device.

After publishing a release, Update to Latest should report up to date when running that version. To test upgrading from keyed v0.65, publish v0.66 with the same signing key and restart v0.65 . For subsequent releases first `git pull --ff-only` to preserve catalog commits, increment Version.h version/build, commit/push, verify CI and tag. Do NOT publish v0.64 and earlier as selectable versions (no OTA). Catalog retains latest 20 signed releases.

## 5. Safety and test limits

- HTTPS via verified SDK CA bundle, no insecure TLS or HTTP firmware transfers. NTP/HTTP/browser time only bootstraps TLS; application-level ECDSA P-256 signature authenticates catalog and SHA-256 binds firmware bytes. Redirects restricted to HTTPS GitHub raw/release asset hosts. HTTP Date cannot authorize installation.
- Use 8 KiB HTTP RX/TX buffers for GitHub release redirects (log hop and URL length without signed query strings). Stream 4 KiB blocks into inactive app slot; compare exact signed size and SHA-256; validate ESP image via esp_ota_end; only then select boot partition. Transfer failures leave running firmware selected. Only the newest signed catalog entry can be installed, and only when its build exceeds the running build. NVS and partition table not rewritten. No download of merged image/bootloader.
- v0.76 adds a persistent trial journal, deferred Arduino rollback confirmation, playback/NVS health checks and verified previous-slot recovery. Bootloader recovery before setup() depends on the installed bootloader; older updaters cannot record the trial or block retrying a failed release. See `docs/OTA_SAFETY.md` before publishing. This is not secure boot or hardware anti-rollback.
- No changes have been made to the remote repository by this package. Workflow publication, ESP32 build, memory consumption, timeouts, redirect handling and real flash writes require verification. Keep stable power because prior hardware experienced brownouts. No guarantee of actual app size until compiling.

See NETWORK_HISTORY.md for previous network troubleshooting and the inner README for earlier engine details.

## v0.67 — ASCII Christmas

Added a sixth animation (`Christmas.cpp`) with a procedural 3D Christmas tree,
spiral garland, colored ornaments, gold ASCII star, five wrapped gifts, snowfall,
and continuous camera orbit. Entry starts at an empty scene; tree grows over
7 seconds and decoration/gift reveal completes around 11 seconds. Orbit period
is approximately 27 seconds. The finished scene continues rather than resetting.
Rendering uses the existing 40×30 ASCII cell grid, depth testing and mirrored
anti-aliased glyph strips. No full framebuffer or new libraries are required.

The new scene is appended to the existing animation order. Wi-Fi remains fixed
at page 2. Settings migrate from cfg4 (or older layouts) to cfg5; legacy Boids
ID 5 is discarded before the new Christmas ID is appended. Old settings records
are left intact for downgrade compatibility; changes saved under cfg5 will not
be visible to older firmware using cfg4. The public signing key in this ZIP is
still a template: retain your actual `OtaPublicKey.h` when merging this version.
Do not overwrite existing signed OTA catalogs or publish until tested.

Host-only animation simulation and bounds checks passed; ESP32 compilation,
actual frame rate, NVS migration on hardware and OTA installation are untested.

## ASCII Snow Globe (local development)

The seventh animation is a miniature Christmas snow globe: snowy chalet, warm
windows, decorated evergreen, snowman, presents, crescent moon, moving chimney
smoke and depth-layered swirling snowfall, in a red and gold pedestal. Uses
60 x 40 ASCII cells and the existing mirrored strip renderer. The scene is
precomposed at entry, with a compact per-cell depth field for moving flakes.
New settings schema cfg6 appends scene ID 6 and migrates cfg5, preserving the
previous order, legacy boot field, credentials, brightness and power mode. Wi-Fi
remains page 2. Version.h is unchanged; bump it before publishing a new release.
Host animation test passed; ESP32 compilation and actual visual/FPS tests pending.


## Daily OTA schedule test

Run `g++ -std=c++11 scripts/test_ota_schedule.cpp -o ota-test` and execute the resulting program to test the pure scheduler on a host. Full ESP32 compile, slot-size check, radio/TLS memory use with high-resolution animations, power stability and real OTA/reboot still require verification. Preserve your provisioned `OtaPublicKey.h` when applying patches; the source ZIP used for this change contains an empty key template. Current version/build: 0.71/71; publish only after testing.

## Current scene set

Lenia, Terrain and Cross have been removed. Four animations remain: ASCII Rain, ASCII Aquarium V2, ASCII Christmas and ASCII Snow Globe. Wi-Fi Settings stays at position 2. NVS cfg7 migrates surviving scene order and default from older layouts, preserving router credentials and power/brightness. If the previous default was removed, the first remaining scene becomes the default. Earlier scene descriptions above are historical.

## ASCII Santa Sleigh

80 × 60 ASCII flight scene with a 3D Santa, sleigh, three animated reindeer, snow, golden trail, moonlit mountains and a parallax village. Appended as scene ID 4; cfg8 migrates cfg7 order and credentials and keeps Wi-Fi Settings at physical page 2.

## v0.71 — NVS persistence hardening

Router credentials are stored in the fixed `ecube-net/wifi1` record (102 bytes, CRC32), independent of the animation registry. `ecube/cfg8` remains the compatible settings record for display, power, scene order/default and mirrored credentials. Boot reads the independent credential record first; if missing or invalid, it tries cfg8 through cfg1. Scene order validation is independent of credential and display recovery. An intentionally empty SSID is authoritative and does not revive an older network. Recovery does not overwrite legacy blobs with defaults. Before installing a newer signed release, both current records are saved if changed, reopened and verified; OTA is deferred if either verification fails. NVS diagnostics report partition address/size, usage, record sizes, CRC status and recovery source without exposing passwords. No change to streaming download, signed catalog, partition table or update schedule.

Both records are in the same physical NVS partition: this protects against settings layout/validation failures, not erasure of that partition. The exact reason for the v0.70 loss is not yet known. If credentials are already missing, restore them in Web settings. To test preservation by the fixed installer, run v0.71 with saved credentials, then OTA to a newer test build. Disable Erase All Flash for USB flashing. Verify settings after reboot. Host mock-NVS tests and ESP32 hardware tests are distinct; hardware migration is not yet verified.
  

### v0.75 OTA compatibility bridge (native C++)

This release changes only the firmware version/build and the OTA version parser in the firmware. It uses `major = build / 100` and `minor = build % 100`, matching the Lua branch: build 75 is `0.75`, build 100 is `1.0`, and build 101 is `1.1`. Existing 0.xx versions remain compatible. Signature, digest, hardware, partition, and strictly increasing build checks are unchanged.

Publish `v0.75` on `main` using the existing signed release workflow. Confirm that every deployed v0.74 (or older compatible) device has installed v0.75 before publishing a signed catalog containing any build >= 100. Old firmware rejects the entire catalog if even one entry has a 1.x version; retaining v0.75 in that same catalog does not make it discoverable by the old parser. Devices that miss the bridge require USB recovery or a separately planned legacy-compatible OTA feed. When merging `lua-dev`, preserve the newest signed `main` catalog and public key; let the release workflow generate new signed catalogs. Do not hand-edit signed JSON or reuse release tags. No downgrade is enabled by this change.

Host regression: `python scripts/test_ota_version.py` (requires g++). ESP32 compilation, slot size and OTA installation still require CI/device verification.

### v0.76 — OTA safety and auto rotation

Native C++ animations unchanged. Set **Automatic rotation** in the Animation pages tab: 0 (off, default) or 1–3600 whole minutes. Rotation follows the configured order, skips Wi-Fi Settings, and restarts its timer after manual changes or maintenance. `ecube/cycle1` is independent of cfg8. See `docs/OTA_SAFETY.md` for rollout, rollback limitations, and device tests. The release workflow now accepts canonical tags across major versions and verifies the tagged commit is on main.

### v0.77 — LAN settings access
While Wi-Fi Settings is active, AP and same-subnet STA HTTP access are enabled without a Web password. Both IP addresses are shown on the display and Web pages. Valid HTTP requests refresh the existing 30-second idle timer; normal animation playback still disables Wi-Fi. Anyone on the permitted subnet can change settings or initiate signed firmware operations. Do not port-forward the Web server.

### v0.78 — Unified Web idle timeout

All management pages send an immediate heartbeat and repeat every 5 seconds over either AP or STA. Authorized HTTP activity resets one 60-second idle timer; simply remaining associated with the AP no longer prevents exit. Active network jobs suspend the timeout and restart the grace period when finished. No Web login/password is added; existing subnet checks, AP password and POST token remain. Mobile browsers may suspend background timers, so keep the page foregrounded for reliable connectivity. Normal animation playback still turns Wi-Fi off.


### v0.79 — Automatic OTA in Wi-Fi Settings and scene restoration

All OTA reboots show the existing Linux-style boot status screen and the full ECUBE title/credit animation before selecting the restored or default scene. The OTA health gate still applies when restoring Wi-Fi Settings.

After entering Wi-Fi Settings, once STA obtains an IP address, one automatic signed firmware check starts (per visit). A newer eligible firmware is installed automatically. Existing boot/midnight checks and the 00:05 retry remain. The 60-second Web idle timer is paused during the network job. A successful Settings check also satisfies the scheduled check and refreshes the next daily deadline. A fresh Settings visit can check again; the page restored just after an OTA skips its redundant entry check. Manual checks remain available.

Before a successful runtime OTA selects the next boot slot, `ecube-ota/resume1` records the permanent string App ID, launcher/app mode, target build and slot. The next compatible firmware restores that scene, not the normal Cover Flow startup. The scene starts from its initial state; internal animation state is not serialized. For Wi-Fi Settings, render the animation behind the verification screen until the existing OTA health trial succeeds (at least 10 seconds and 60 frames), then reopen Settings and reconnect AP/STA. This preserves the rendering health check. The usual 60-second idle exit applies after restoration. Cold-boot OTA still uses the normal Cover Flow startup. A failed transfer or stale handoff does not redirect a normal boot. This is a forward-looking feature: v0.78 cannot record the scene when it installs v0.79. Test with v0.79 as the installing firmware and a newer compatible build.

See `docs/OTA_SCENE_RESUME.md` for implementation and device test instructions.


## v0.80 — Cover Flow launcher and app gestures

- Ordinary boot always opens Cover Flow at the first configured app. Tilt forward 25 degrees for 400 ms to return to Cover Flow.
- Tilt left/right by at least 16 degrees for 400 ms to browse; keep holding to repeat every 400 ms. There is no additional gesture cooldown. Tilt backward by at least 25 degrees for 400 ms to open the selected app. Return to upright after a mode transition to re-arm input. Pitch/roll gating rejects diagonal tilts. Direction signs are in `Gesture.h` and require hardware verification.
- Serial: `m` opens the menu, `n`/`p` browse (also open menu from an app), `e` opens the selected app. The existing optional physical button opens/exits the selected app. No new button or sensor required.
- Six static multicolor pixel-art covers with separated frames follow the configured Web order; Settings remains in its existing position. Covers slide with exponential easing. Opening expands the selected cover; returning shrinks it into the carousel, with a 240 ms eased cover-only transition. The live app framebuffer is not captured. Only the active app or the menu is allocated; the existing 16-row DMA strips and mirrored glyph renderer are reused.
- Exiting an app frees it after its worker and DMA complete. The menu retains the selected app. Returning to a running app starts its animation afresh. Settings idle/error exits return to the menu. At 0% configured brightness the menu uses a temporary 15% recovery brightness, restored when an app opens.
- Auto rotation keeps its original behavior inside animations and is paused in Cover Flow and Settings. OTA jobs and health trials lock gesture navigation. Successful OTA still plays the complete Linux status and ECUBE title sequence; restore the selected menu card only after health confirmation, or restore the original app/Settings as before. Resume scene IDs 0–5 are unchanged; 6–11 represent menu selection of the corresponding app. Future firmware must preserve this mapping.
- Host tests: `python scripts/test_coverflow.py`, `g++ -std=c++11 scripts/test_gesture.cpp -o gesture-test`, and the existing regressions. Hardware compile, tilt orientation, rendering speed, optical appearance and OTA reboot are not yet verified. Preserve the real repo's current signed `ota/` catalog and public key when applying the patch. Confirm that v0.80 is unused before tagging.

### Cover Flow follow-up
Wi-Fi Settings displays RUNNING... while starting/connecting, CHECKING OTA... during the automatic check, then AP/STA addresses; navigation is locked until the startup/check finishes. Last App persistence is removed; legacy records are ignored and left untouched. OTA handoff remains independent and requires stable scene IDs.

**v0.80 stable OTA IDs:** `AppIds.h` defines the permanent IDs and generates the native registry. Never reuse an ID. A removed app falls back to Cover Flow with the first configured app highlighted. Legacy 16-byte numeric resume records are intentionally discarded, so the first update from a numeric-record installer opens Cover Flow. The new 48-byte record uses the same NVS key with new magic; existing trial1 and cfg8 layouts are unchanged. This change does not make other index-based settings or renderers dynamically reorderable; update those separately when changing the app registry.

## v0.81 — Gift Cat
Native C++ 3D ASCII gift-box/cat animation, 15-second loop, permanent ID `gift_cat`, Cover Flow icon and Web order support. Six animations plus Settings. `cfg9` appends the new animation to the migrated `cfg8` order; cfg8 is retained for rollback, and the first OTA trial accepts a verified equivalent cfg8 record. Ordinary boot still opens Cover Flow. Preserve the live signed catalog and OTA public key. Host tests cover the cat loop and strip safety, not ESP32 FPS or physical display.

## v0.82 — OTA verification

The health trial requires 10 seconds from the first completed frame and 60 frames. The selected test animation still updates and renders each strip, but a mirrored verification UI replaces the pixels before SPI DMA. The 90-second deadline, NVS checks and rollback policy are unchanged. Both startup animations still play.

## v0.83 — Gift Dog
Replaces Gift Cat in the same menu slot with a floppy-eared puppy, red collar, gold tag, wagging tail and hearts. New permanent ID `gift_dog`; removed `gift_cat` OTA targets fall back to the menu. cfg9 remains unchanged.

## v0.84 — Border Collie
Gift Dog retains its stable ID. Lid clears before puppy rises, then puppy hops forward above the rim and lands in front. Black-and-white coat, chest ruff, separate legs, feathered white-tipped tail and red collar.

## v0.85 — Relaxed Border Collie
Continuous seated adult-proportioned collie, relaxed eyes, smile, collar, wagging tail and floating hearts. No gift-box sequence. Stable gift_dog ID retained.

**v0.86:** Web animation ordering is removed; Cover Flow and autoplay use the built-in order (Settings remains second in Cover Flow). Legacy cfg9 order fields remain stored for OTA health checks and rollback compatibility but do not control navigation. Automatic rotation remains configurable.


**v0.90 — ASCII Snowman:** permanent ID `snowman`, seven animations plus WiFi Settings. Left/right 16° or back 25° for 400 ms triggers directional head rolling once per neutral rearm. Forward 25°/400 ms exits normally. Head rolls for 2.2 s, stays absent for 5 s, then regrows during a 4.2 s snowstorm (full size after 3.4 s of growth); extra tilt events while recovering are ignored. Native 80×60 ASCII mesh renderer and double-buffered character snapshots. `cfg10` migrates `cfg9` by appending Snowman and retains old keys. Preserve the signed OTA catalog/public key. Hardware visual and performance checks remain required.
