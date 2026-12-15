# ECUBE Engine 0.59 — OTA preparation

**Diagnostic only; no firmware installation, release publication or rollback is implemented yet.**

1. Arduino IDE: ESP32 core 3.3.12, same board as v0.58, Flash 4MB, Partition Scheme **Minimal SPIFFS (1.9MB APP with OTA)**. Open `ECUBE_Engine/ECUBE_Engine.ino`. The sketch includes `partitions.csv` with two 0x1e0000-byte app slots. Upload by USB once; do not erase all flash if you want to retain existing NVS. Back up important data before repartitioning (old filesystem contents are not preserved reliably).
2. Visit ECUBE AP / System settings; enter 2.4GHz router credentials and save. Firmware tab saves the `ota_auto` preference separately from cfg4 (default true). It controls the boot diagnostic only in v0.59. Restart.
3. Serial 115200: expect OTA partition sizes 1966080 each, then `[ OK ] Router WiFi`, `[ OK ] GitHub HTTPS` (HTTP 200). Empty SSID or disabled check skips. Timeout/network errors proceed to animations. Wi-Fi is turned off after check. Certificate verification uses selected public roots; NTP is required. No token or router password should be committed.
4. Create a GitHub repository of your choice (private until you review licensing/source visibility). Upload this directory's contents, including `.github` and `.gitignore`. The workflow builds on pushes and manual runs and stores diagnostic binaries in Actions artifacts, not Releases. Verify successful build before changing OTA logic.
5. For a public firmware repository, set `ECUBE_GITHUB_REPO` in `ECUBE_Engine/Version.h` to `owner/repo`. If empty, the test uses GitHub `/rate_limit`; otherwise it probes `/releases/latest` and reports 404 if no public release is available. No release JSON parsing or firmware downloading yet.

Next: verified streaming OTA + release manifest, then history selection/AP+STA and recovery tests. Do not publish this diagnostic build as an installable OTA release: it cannot install further versions. Before release, review all included code and upstream licenses, TLS trust roots, and bootloader rollback support. The previous README and licenses are preserved inside the sketch directory.
