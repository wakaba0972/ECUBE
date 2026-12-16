# OTA scene handoff (v0.79)

## Behavior

- Every successful OTA reboot (boot, midnight, Settings or manual Web install) runs the full Linux-style boot/status screen, holds it for 3 seconds, then plays the existing ECUBE title/credit animation through its fade to black. Only then does scene selection start. The Settings health-trial gate remains in effect. Normal boots use the same sequence.
- Boot check: unchanged normal Cover Flow startup.
- Scheduled midnight/00:05 check: captures the current native scene before launching the network task. If no update, the scene continues. If a transfer fails after animation suspension, the current scene is recreated as before. If update succeeds, the new compatible firmware starts the same scene ID again.
- Wi-Fi Settings: on STA connection with nonzero IP, launch one automatic check per visit. Only signed, eligible newer builds install. Other network operations and health/safe mode defer automatic checks. On successful update and reboot, the existing normal-animation trial runs for at least 30 seconds and 60 frames; then Settings is reopened. Its first automatic check is skipped to avoid a duplicate. AP and STA reconnect normally and the 60-second Web idle timeout applies once the page is idle. A fresh manual visit may check again.
- Manual Web firmware install: same Settings restore behavior. Ordinary reboot uses the normal Cover Flow startup.
- Scene ID is preserved, not animation progress, timers, particle state or HTTP sessions. Autoplay timing restarts at the restored scene.

## Persistence and ordering

`ecube-ota/resume1` is a separate 48-byte NVS record: versioned magic, target build, target partition address, launcher flag, and 32-byte NUL-terminated permanent App ID. The OTA safety journal (`trial1`) is unchanged. After signature/digest/image verification and staging `trial1`, persist and reread `resume1` before `esp_ota_set_boot_partition`. If persistence fails, cancel staging and keep the running firmware. A cold-boot OTA clears any stale record instead of saving a scene. At boot, match build and slot and require a pending/confirmed matching OTA safety journal. Stale or malformed handoffs are ignored. Consume a valid record only after health confirmation (or a confirmed boot after interruption). A failed trial/rollback cannot restore the rejected target's handoff. If the erase fails, log it; a matching confirmed boot may retry restoration. No partition or existing configuration layout changes.

## Verification

Host: `python scripts/test_ota_resume.py` exercises actual persistence functions and extracted trigger/restore blocks against mocks, and verifies integration ordering. `python scripts/test_ota_safety.py` covers actual journal eligibility with mocked flash/boot state. These tests do not compile the entire ESP32 firmware or simulate physical brownouts.

Hardware (after CI compile and USB smoke test; use a private test device with USB recovery):

1. Run v0.79 with saved Wi-Fi credentials. Enter Settings; verify `OTA: WiFi Settings automatic check` occurs once after a STA address is assigned. Stay on page with Web heartbeat. Verify no-update or failed check leaves Settings usable. Exit and reenter; verify another check can occur.
2. Install a newer compatible signed test build (e.g. v0.80 with the same code and bumped version) from v0.79. Enter Settings, confirm download and `OTA resume staged: id=wifi_settings menu=0`. After reboot, confirm `OTA resume pending: id=wifi_settings menu=0`, health confirmation, then `Scene: WiFi Settings`, AP/STA and Web access. Verify no repeated auto-check on restored entry. The page can time out after 60 seconds without HTTP activity.
3. On a separate newer build, trigger scheduled update while a non-default animation is playing. Verify `OTA resume staged: id=<app_id>` and post-reboot `Scene:` matches. Animation starts from its beginning. Do not modify production time or catalog solely to test without USB recovery.
4. Reboot normally after successful restoration: Cover Flow appears; no stale resume log. Test failed transfer and interrupted staging on a bench device; old firmware should remain selected or roll back as existing safety policy permits.
5. Verify NVS Wi-Fi/brightness/order/autoplay settings, existing animation FPS, and Web heartbeat. Check actual ESP32 memory and slot size before release.

First install of v0.79 from v0.78 or earlier cannot restore the original scene, because the installing firmware must write the handoff before reboot. Future destination builds must retain the handoff reader and stable scene-ID mapping.

**v0.80 stable OTA IDs:** `AppIds.h` defines the permanent IDs and generates the native registry. Never reuse an ID. A removed app falls back to Cover Flow with the first configured app highlighted. Legacy 16-byte numeric resume records are intentionally discarded, so the first update from a numeric-record installer opens Cover Flow. The new 48-byte record uses the same NVS key with new magic; existing trial1 and cfg8 layouts are unchanged. This change does not make other index-based settings or renderers dynamically reorderable; update those separately when changing the app registry.
