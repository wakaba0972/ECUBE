# Cover Flow v0.80

## Gesture contract

| Input | Threshold | Duration | Result |
|---|---:|---:|---|
| Left/right | roll >= 16°, abs(pitch) < 15° | 400 ms | browse |
| Held left/right | same | 400 ms after first | repeat |
| Back | pitch >= 25°, abs(roll) < 15° | 400 ms | enter |
| Forward | pitch <= -25°, abs(roll) < 15° | 400 ms | exit |
| Neutral | abs(pitch), abs(roll) < 12° | sample | re-arm after mode change |

`COVER_ROLL_SIGN` and `COVER_BACK_SIGN` may be reversed independently for physical mounting. Invalid IMU samples or >150 ms sample gaps reset the recognizer. Gestures are evaluated only on the main-loop owner. Sustained forward tilt is reserved for exit. There is no extra cooldown; a new direction must still satisfy its 400 ms hold. Serial/button debug input is unchanged.

## State and resources

Ordinary boot always opens Cover Flow. Menu uses six multicolor pixel-art icons and separated frames. It is a static strip renderer, not a live app preview. Transitions are 240 ms eased cover expansion/shrink with background fade. On exit the old app is destroyed before cover rendering, so the shrinking view is the ASCII icon, not a live screenshot. Settings timeout returns to the menu. There is no Last App persistence, no new partition, no change to the five existing animation renderers, and no added Wi-Fi service during playback. The Aquarium source changes only to expose the existing bias-corrected vertical gyro sample. OTA resume uses permanent string IDs and a separate launcher flag; old numeric records are ignored.

## Hardware acceptance checklist

1. USB flash using ESP32 PICO-D4, Minimal SPIFFS, erase-all disabled; keep the provisioned key.
2. Boot upright, verify Linux status and ECUBE title, Cover Flow, Wi-Fi credentials and brightness.
3. Tilt forward for 400 ms in each of the five animations, browse all six covers and enter by backward tilt. Verify left/right/back direction and neutral re-arm, no false exits with brief or diagonal app motion, and serial m/n/p/e fallback.
4. Repeat browse and open/exit; compare free heap, largest block, FPS and optical mirroring. Verify brightness 0% can still recover via menu.
5. WiFi Settings AP and STA access, heartbeat, idle return; verify auto rotation remains paused in menu.
6. Test OTA using a newer compatible build: capture app/Settings/menu, complete both boot animations, pass health trial and restore correct app/selection. Verify failures do not leave a stale screen or disable menu navigation. Do not release to remote devices until the above is verified.

## Host validation

Gesture tests cover 400 ms hold and repeat sample boundaries without cooldown, repeat, neutral gate, diagonal rejection, forward exit, invalid samples, expiry and timer wrap. The actual strip renderer is compiled against Arduino stubs, exercised over all six covers and reordered slots, both sliding directions and 12 zoom steps, with guard words and ASan/UBSan. Existing signed OTA, NVS, LAN heartbeat, schedule and autoplay tests are retained. Host tests are not an ESP32 build or real gesture calibration.

### Menu startup
Ordinary boot highlights the first configured animation. The legacy lastapp1 record is ignored and not erased. OTA restoration overrides ordinary startup; future releases must retain or explicitly migrate stable scene IDs. The legacy cfg8.first field remains for binary compatibility.

Wi-Fi Settings startup remains navigation-locked until AP/STA startup and the initial automatic OTA check settle.

**v0.80 stable OTA IDs:** `AppIds.h` defines the permanent IDs and generates the native registry. Never reuse an ID. A removed app falls back to Cover Flow with the first configured app highlighted. Legacy 16-byte numeric resume records are intentionally discarded, so the first update from a numeric-record installer opens Cover Flow. The new 48-byte record uses the same NVS key with new magic; existing trial1 and cfg8 layouts are unchanged. This change does not make other index-based settings or renderers dynamically reorderable; update those separately when changing the app registry.
