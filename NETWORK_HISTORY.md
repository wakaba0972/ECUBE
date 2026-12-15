# ECUBE Engine 0.64 — OTA preparation

**Diagnostic only; no firmware installation, release publication or rollback is implemented yet.**

1. Arduino IDE: ESP32 core 3.3.12, same board as v0.58, Flash 4MB, Partition Scheme **Minimal SPIFFS (1.9MB APP with OTA)**. Open `ECUBE_Engine/ECUBE_Engine.ino`. The sketch includes `partitions.csv` with two 0x1e0000-byte app slots. Upload by USB once; do not erase all flash if you want to retain existing NVS. Back up important data before repartitioning (old filesystem contents are not preserved reliably).
2. Visit ECUBE AP / System settings; enter 2.4GHz router credentials and save. Firmware tab saves the `ota_auto` preference separately from cfg4 (default true). It controls the boot diagnostic only in this diagnostic build. Restart.
3. Serial 115200: expect OTA partition sizes 1966080 each, then `[ OK ] Router WiFi`, `[ OK ] GitHub HTTPS` (HTTP 200). Empty SSID or disabled check skips. Timeout/network errors proceed to animations. Wi-Fi is turned off after check. Certificate verification uses the SDK built-in bundle or public PEM root groups; NTP is preferred; HTTP Date, browser time and saved time provide approximate clock references. No token or router password should be committed.
4. Create a GitHub repository of your choice (private until you review licensing/source visibility). Upload this directory's contents, including `.github` and `.gitignore`. The workflow builds on pushes and manual runs and stores diagnostic binaries in Actions artifacts, not Releases. Verify successful build before changing OTA logic.
5. `ECUBE_GITHUB_REPO` is set to `wakaba0972/ECUBE`. The HTTPS probe uses HEAD on `https://raw.githubusercontent.com/wakaba0972/ECUBE/main/ota/latest.json`. A verified 404 means connectivity works but the index is absent; a 200 means the file is reachable, not that its contents have been verified. No REST API calls, JSON parsing or firmware downloading yet.

Next: verified streaming OTA + release manifest, then history selection/AP+STA and recovery tests. Do not publish this diagnostic build as an installable OTA release: it cannot install further versions. Before release, review all included code and upstream licenses, TLS trust roots, and bootloader rollback support. The previous README and licenses are preserved inside the sketch directory.

## v0.60 network diagnostics

Settings scene starts AP+STA after 3 seconds, keeps the AP usable even if STA fails, and uses a 15-second STA timeout. Web access remains restricted to the ECUBE AP interface (192.168.4.1), not the router IP. System settings displays live network status; save credentials to reconnect, or use Test connection / Reconnect. Scan networks temporarily disconnects STA and reconnects saved credentials after scanning; refresh the page for SSID suggestions. Test GitHub HTTPS uses a separate task and keeps TLS certificate validation. Scan and HTTPS test prevent scene switching while active; idle timeout is paused during diagnostics. AP channel changes can briefly disconnect the phone. Passwords are not printed to Serial. Open AP is retained for diagnostics only; do not use in untrusted surroundings. No actual OTA install yet.

## v0.61 clock fallback

- Try NTP for 3 seconds when the clock is unset; then send HTTP HEAD to Google and Cloudflare without following redirects. Parse the UTC Date header from successful or redirect responses. If neither works, try a previously saved time reference. An already initialized clock (including browser time) is reused.
- System settings has an explicit **Sync time from browser** button. It accepts a bounded Unix timestamp via the existing AP-only, token-checked POST interface. It is disabled while network tests/scans are active by the server. The AP is still open, so this is only a diagnostic feature for trusted local surroundings.
- GitHub HTTPS still checks the configured CA roots; after verified HTTP 200/404 the server Date, if valid, refreshes the clock and is saved to NVS at most once per day of forward time. Time bootstrap is approximate and not an authenticated independent time source. An attacker can influence HTTP or local browser time; saved time may be stale. Do not enable firmware installation until independent firmware signature verification and recovery are implemented.
- Logs show clock source, HTTP Date status, GitHub Raw DNS and HTTP status, and TLS error details. The Web status displays the current clock source. Connection/read timeouts and DNS retries may extend total startup time; failures still proceed to animations. No GitHub repository writes are performed by this firmware.

## v0.62 DNS and routing diagnostics

- Correct the resolver check: require hostByName return value 1 and a usable IPv4 address. Previously a negative return code could pass a boolean test.
- Report IP, subnet, gateway and DNS servers on boot and Web STA connection. Select STA as the default outgoing interface before probing.
- System settings / DNS settings: Automatic + Google fallback (default), DHCP only, or Manual. The two manual DNS addresses are stored separately in NVS; saving reconnects STA. DHCP still assigns the IP and gateway. DNS overrides apply at the next GitHub probe (boot or manual). Fallback remains in effect until reconnection/radio shutdown.
- Try DHCP resolver first, then 8.8.8.8 and 8.8.4.4 in fallback mode. DNS resolver timeouts may increase startup duration. No Cloudflare DNS or campus-specific DNS is hardcoded.
- Test TCP 443 on the resolved IP before clock synchronization and HTTPS. If DNS fails, test TCP on 185.199.108.133 (a sample address from the user's lookup; diagnostic only, not a permanent endpoint). TLS continues to use the hostname and CA verification. Verified HTTP 404 remains a successful connectivity test.
- Test GitHub HTTPS from System settings; inspect Serial at 115200. If DHCP and fallback fail but direct TCP succeeds, try manual DNS 120.107.179.10 on the campus network. If direct TCP fails too, test Internet sharing with another client or a phone hotspot. A single direct-IP failure is not proof of a general routing failure.
- All animation sources and partition layout remain unchanged. No OTA firmware installation or repository upload. ESP32 compile and hardware tests have not been run.

## v0.63 TLS diagnostics

- Replaces the previous ten PEM roots with a compact custom ESP-IDF 5.x CA bundle generated from the certifi public trust store. See CA_BUNDLE_SOURCES.txt for source version and root list. This is a selected set, not the full OS store. No insecure fallback.
- Logs bundle initialization status, size and numeric TLS error. Manual Test GitHub HTTPS additionally sends independent verified HEAD requests to github.com releases and release-assets.githubusercontent.com; any positive HTTP status confirms TLS, not actual asset availability. Boot checks Raw only. No redirects followed and no firmware downloaded.
- DNS/time fallback, animations and flash partitions are unchanged. Certificate chain observed on the device is not yet known. The bundle format has been checked offline; ESP32 compilation and hardware TLS tests remain necessary.
- This diagnostic firmware does not authenticate/install firmware. Before production OTA, audit current CA trust and add independent signed firmware verification, authenticated management access and recovery.

## v0.64 TLS compatibility
- Removes custom binary CA bundle after ESP_ERR_INVALID_ARG. Uses ESP-IDF esp_http_client with SDK built-in trust bundle when configured, then standard public PEM root groups. No insecure fallback. Hostname verification stays enabled.
- Logs SDK version, TLS error and verification flags when available. HEAD only; no redirects or firmware writes.
- Exact installed SDK configuration and hardware results remain unverified; no Arduino toolchain in this environment.
