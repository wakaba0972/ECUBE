# v0.76 — OTA safety and rotation

## Installation / rollout

Base: v0.75 native C++. Keep PICO-D4 / Minimal SPIFFS, Erase All Flash disabled, Arduino-ESP32 3.3.12 and existing public key. No partition table, bootloader, eFuse, key, animation or signed catalog changes. Prefer overlay patch on a clean, up-to-date main checkout; do not overwrite freshly published catalogs with an old full ZIP. Commit main and run CI before tagging v0.76. Verify locally by USB before publishing remotely.

The existing signed OTA catalog protocol and strict upgrade-only normal path remain. v0.74 must receive v0.75 or another compatible 0.x bridge before a catalog containing build >=100 is published. v0.76 uses the same canonical mapping as Lua (`build / 100`, `build % 100`). When merging Lua, port the safety module, Arduino hook, stage/transfer/health integration, NVS rotation record and publication checks; preserve signed main catalogs and release history. Do not tag an unmerged development branch.

## Health and recovery

- Before modifying inactive app flash, record transfer state and discard any old fallback metadata that would become stale. Transfer failure retains the selected current image. After signed length/hash and ESP image validation, persist a trial record (previous and target address/build, previous image digest, attempts, rejected floor, last event) in `ecube-ota/trial1`. Read it back before selecting candidate.
- On the candidate's boot, increment attempt before display initialization. Defer Arduino's default immediate confirmation with `extern "C" bool verifyRollbackLater(void)`. If ESP-IDF reports pending verification, confirm via native OTA API only after application health succeeds. Skip network/automatic update and navigation during trial.
- Health requires 30 seconds since the first completed animation frame, at least 60 completed frames, and read-only verification of cfg9 + wifi1 (or equivalent migrated cfg8 on first v0.81 boot). It tests the active scene, not every scene, network, or sensor. The health deadline is 90 seconds after trial begins. A timer requests restart on timeout; a 5-second worker wait timeout also restarts. Neither replaces the hardware watchdog.
- On native rollback-enabled bootloaders, reset before confirmation should restore the previous valid app. On application-only fallback, after three unconfirmed attempts that reach the journal code, the next boot attempts verified previous-slot recovery. On explicit health failure it tries immediately. Validate recorded previous image digest and slot layout, persist rejected build before switch, and use ESP image validation on boot selection. The previous slot is no longer available once overwritten during a subsequent update.
- Failed builds are blocked through the recorded build number; a newer signed build can be installed on a recovered compatible firmware. Interrupted staging is distinguished when possible; an aborted target is treated conservatively as failed. If the journal cannot be read, or rollback cannot be safely performed, use safe mode (automatic update disabled, Rain preferred, manual navigation retained) or USB recovery. No arbitrary downgrade by web or unsigned image is allowed.
- Firmware web page shows journal status and last recorded transfer/trial event; if a confirmed journal-backed previous image is available, a separately confirmed POST can select it and block reinstall of the current build. Network failures before flash writing are shown in the current-session status, not journaled.

**Important limitations:** The Arduino SDK config flag is logged, but actual bootloader support is only proven by a real pending-state/reboot test. The already-installed v0.75 and earlier updater does not stage a journal. Its first upgrade to v0.76 depends on native rollback for failures before setup; if the old app is restored it cannot enforce the new quarantine policy. Manual previous-slot rollback is not offered after an unjournaled legacy upgrade. Prefer local USB installation for the first v0.76 validation, then OTA to a controlled v0.77 test build with the same safety code. Future firmware must retain the protocol and boot hook; without native rollback, a firmware that never reaches application setup cannot be rescued by an application journal. No eFuse/secure-boot changes. A bad confirmed release, power loss, hardware damage or flash corruption may still require USB. Keep known-good firmware and physical access. Do not distribute an intentionally failing test binary through the production catalog.

## Physical validation checklist (not run by this package)

1. Compile and check app <= 1,966,080 bytes. USB flash v0.76 without erasing NVS; confirm Wi-Fi, scenes, brightness, tilt, normal FPS. Inspect `OTA safety: image state=... native pending=...`.
2. On a controlled device/test channel, install a higher build with this same module. Watch `OTA trial staged`, `OTA trial`, and `OTA trial confirmed` after 30 seconds of playback; verify Wi-Fi credentials survive and daily update scheduling resumes. Native-only path may log pending without a staged journal. Reboot and verify durable status.
3. Exercise manual restore after a journal-backed update; confirm previous build starts, rejected build isn't installed again, and a newer signed build can update.
4. In a controlled test channel only, exercise boot reset before health, health failure, download interruption, and power loss at stage/boot boundaries. Check native rollback behavior vs application fallback and recovery status. Keep USB attached/available.
5. Web > Animation pages > Automatic rotation: 0, 1, 3600; verify 1 minute changes, configured order, skipped Wi-Fi page, manual timer reset, persistent setting after reboot, invalid input rejected. Check 0 disables. Longest interval and millis wrap are host tested, not 60-hour physical tested.

## Host tests

Run from repository root (Python 3, g++, OpenSSL):

```
python scripts/test_ota_safety.py
python scripts/test_release_catalog.py
python scripts/test_ota_version.py
python scripts/test_nvs_settings.py
g++ -std=c++11 scripts/test_autocycle.cpp -o /tmp/ecube-cycle && /tmp/ecube-cycle
g++ -std=c++11 scripts/test_ota_schedule.cpp -o /tmp/ecube-schedule && /tmp/ecube-schedule
```

The safety tests compile application logic with simulated IDF/NVS/boot state. The release tests generate ephemeral P-256 keys and synthetic bytes, not production firmware or keys. ESP32 compilation, actual rollback, OTA, power-loss behavior, UI and 30+ FPS remain hardware validation tasks.

References: ESP-IDF 5.5 OTA API documentation (https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32/api-reference/system/ota.html); Arduino-ESP32 3.3.12 `cores/esp32/esp32-hal-misc.c` verifyRollbackLater hook (https://github.com/espressif/arduino-esp32/blob/3.3.12/cores/esp32/esp32-hal-misc.c).
