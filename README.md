# ECUBE Engine v0.65 — signed OTA preview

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
git commit -m "ECUBE v0.65 signed OTA preview"
git branch -M main
git remote add origin https://github.com/wakaba0972/ECUBE.git
git push -u origin main
```

If remote already has commits, clone it and copy the source into that working tree, preserving `.git` and existing `ota` catalogs. Do not force-push. Confirm `ECUBE firmware build` succeeds in Actions. It compiles with 3.3.12 and verifies binary size <= 1966080. Download artifacts or compile the exact same keyed source in Arduino IDE. Choose 4 MB Flash / Minimal SPIFFS with OTA, erase-all disabled; USB upload once. Use stable power. v0.64 already has the expected partition table. No OTA scheme changes are needed.

## 3. Web management

Enter the second scene, wait 3 seconds. NEW: the `ECUBE` AP is WPA2-protected with a randomly generated 12-character password displayed on the third line (changes each session). The IP remains 192.168.4.1; ignore any saved open-network profile and reconnect. This intentionally replaces the open AP to protect firmware/settings access. Router credentials and automatic update preference are preserved in NVS. Firmware tab: current version, auto update (default true), Refresh versions, select compatible release, Install selected version, progress. Manual non-latest installation disables automatic updates before changing the boot slot. Re-enable to resume auto update. Local AP-only access and form token remain required; AP+STA and tilt/idle lock while updating remain active. No OTA access on router interface. After installing a version, the device restarts; the AP closes and its password changes when reopened.

## 4. Publish first release after successful USB test

```powershell
git tag v0.65
git push origin v0.65
```

The tag must match `ECUBE_VERSION` and `ECUBE_BUILD` in `Version.h`. Release workflow builds the tagged commit, validates the key against tagged and main public-key headers, verifies prior index, signs the bounded catalog, publishes `firmware.bin` and signed `manifest.json`, then commits signed `ota/latest.json` and `ota/versions.json` to main. It does not publish untagged development builds. If main is protected, allow the appropriate workflow write or publish the generated index via your reviewed process. If index push fails after the release is created, recover via a reviewed commit of the generated signed index or a NEW release; do not overwrite a released tag. GitHub Raw caching can delay visibility. Keep release tags/assets immutable. Current firmware uses `versions.json` as the single source of truth for latest and manual versions. No GitHub REST API request from the device.

After publishing v0.65, Refresh versions should show v0.65 current. To test upgrading, first `git pull --ff-only` to preserve the workflow's catalog commits; set version `0.66` and build `66` in Version.h, make a small visible/testable change, commit/push main, ensure CI passes, then tag/push v0.66. Restart v0.65 with auto-update enabled; test manual downgrade to v0.65 and confirm auto-update is off. Do NOT publish v0.64 and earlier as selectable versions (no OTA). Catalog retains latest 20 signed releases; prior releases can be archived on GitHub.

## 5. Safety and test limits

- HTTPS via verified SDK CA bundle, no insecure TLS or HTTP firmware transfers. NTP/HTTP/browser time only bootstraps TLS; application-level ECDSA P-256 signature authenticates catalog and SHA-256 binds firmware bytes. Redirects restricted to HTTPS GitHub raw/release asset hosts. HTTP Date cannot authorize installation.
- Stream 4 KiB blocks into inactive app slot; compare exact signed size and SHA-256; validate ESP image via esp_ota_end; only then select boot partition. Transfer failures leave running firmware selected. Manual downgrade allowed only to signed compatible catalog versions >=65. NVS and partition table not rewritten. No download of merged image/bootloader.
- This does not yet guarantee automatic recovery from a new firmware that successfully installs but crashes after reboot. ESP-IDF bootloader rollback config, health checks, anti-replay/anti-rollback policy and recovery testing are not implemented; old signed versions remain valid by design. An approximate clock or old cached signed catalog is not proof of freshness. Keep USB access; verify both directions of OTA and interruption during download before gifting. No remote production release until tested. If needed use USB with v0.64 or keyed v0.65 to recover. Do not enable secure boot/eFuse features casually.
- No changes have been made to the remote repository by this package. Workflow publication, ESP32 build, memory consumption, timeouts, redirect handling and real flash writes require verification. Keep stable power because prior hardware experienced brownouts. No guarantee of actual app size until compiling.

See NETWORK_HISTORY.md for previous network troubleshooting and the inner README for earlier engine details.
