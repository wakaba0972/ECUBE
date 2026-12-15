# ECUBE Engine v0.18

Arduino IDE / ESP32-PICO-D4 / Arduino-ESP32 3.3.12. Open ECUBE_Engine.ino from this folder (keep all .cpp/.h files alongside it). Use the same board settings as your working Native DMA sketch. No external Arduino libraries are required. Serial Monitor: 115200, send n or p to switch. To enable physical button, set BUTTON_GPIO in Config.h to the verified GPIO and BUTTON_ACTIVE_LOW to the verified polarity. Do not use LCD pins 2,4,5,18,23 or flash pins. The engine does not initialize SD/WiFi/Bluetooth.

Scenes: Gyrorbium (64x64 float FFT), ASCII Rain, 3D perspective Perlin wireframe flyover (33x36 world-space grid). Lenia uses fixed simulation steps as in the previous sketches; Rain and Terrain use elapsed seconds. No automatic scene changes or respawn. One scene object is allocated on heap at a time. A contiguous block of about 65–80 KiB is needed for the larger scenes; allocation failure skips to the next scene. The persistent DMA buffers use 15 KiB. The worker updates live state while the loop renders an immutable snapshot. At each frame boundary, worker and DMA complete before snapshot publication or scene destruction.

To add a scene: implement Animation interface in a new .cpp, declare a factory in Animation.h, register it in ECUBE_Engine.ino. renderStrip writes exactly 240*16 host-order RGB565 pixels; the display module handles wire byte order. Keep live and snapshot storage separate. Do not touch the LCD from the worker. Use destructor/RAII to release scene resources.

Display pins and initialization copied from previously working Native DMA sketch (40 MHz, SPI3, mode 3, no CS). Font copied from the user's TFT_eSPI_ECUBE library, original Adafruit_GFX 5x7 font. Lenia seed from Bert Chan's catalogue (see https://github.com/Chakazul/Lenia/blob/master/Python/animals.json).

v0.2 removes SmoothLife and replaces Terrain.cpp. The camera moves forward through a fixed periodic Perlin height field. Adjust SPEED, RELIEF, CAMERA_H, FOCAL and NOISE_SCALE in Terrain.cpp (if changing NOISE_SCALE, update PERIOD to 256 / NOISE_SCALE). Near-plane and screen clipping are applied before strip rasterization. No OTA changes. ESP32 compilation, physical display and GPIO not tested.

v0.3 adds ASCII 3D Cross (Cross.cpp). Two intersecting rectangular solids form an extruded Latin cross. A perspective ray per character cell finds the nearest visible surface and selects a glyph by directional lighting. 40x30 characters using the existing 5x7 font, black background, grayscale. Adjust SPEED_X, SPEED_Y, CAMERA and FOCAL in Cross.cpp. Live and render character grids total 4,800 bytes; no full framebuffer. Existing scenes and display driver unchanged.

v0.4 adds ASCII Aquarium (Aquarium.cpp): six independently swimming fish with mirrored ASCII sprites and moving tails, 18 rising bubbles (o/O), seven swaying seaweed plants ((/)), animated waterline and ASCII substrate. Uses a 40x30 character grid, existing font, separate live/snapshot grids (9,600 bytes total), no full framebuffer. The scene is registered after Cross; serial n/p and configured button work as before. Existing animation and display implementations unchanged. Inspiration: classic terminal asciiquarium and the embedded ASCII Aquarium style; sprites and implementation written for this engine. ESP32 compilation and hardware not tested.

v0.7 replaces Aquarium.cpp with Aquarium V2: one fish, two rooted swaying plants, no waterline or substrate. Automatic sinking food, eye @ on eating, growth over five pellets, independent glyph scale oscillation then shrink. Bubbles only emitted probabilistically by fish. Existing scene order and driver unchanged. Host test only, no ESP32 hardware test.

v0.8 increases effective bubble emission probability from 15% to 30% per breath (0.85 s). Fixes swapped active/large initializer fields; large bubbles occur one third of the time. Maximum six bubbles unchanged.

v0.9 refines Aquarium: smaller head/raised eye, mirrored forward-only swimming with bounded vertical steering, variable-sized o/O food, @ only at maximum growth/shake, larger maximum scale 7.5 with intentional screen clipping. Fish shrinks after shake before resuming feeding. Bubble settings unchanged. Other scenes unchanged.


v0.10: nonlinear growth (meal progress ^ 2.6), short peak shake (0.85 s), fast shrink, fish bubbles proportional to scale at emission, independent sparse floor bubbles (max 3). No waterline or substrate.


v0.11: eye @ also oscillates in size and vertical position during peak shake. Floor bubble spawn attempts every 2.3–4 seconds (previously 3–5); cap remains 3. Other scenes unchanged.


v0.12: mouth also shakes at peak; growth requires eight pellets instead of five and scale changes at 4 units/s instead of 8. Fish-emitted bubble glyph size is 65-80% of the normal eye glyph scale at emission. Floor bubbles unchanged.


v0.13: skips growth targets 6 and 7; the sixth pellet advances from stage 5 directly to stage 8. Earlier targets, continuous growth speed, peak shake and shrink are unchanged.


v0.14: final growth target reduced to 6.5; final growth speed increased to 8 scale units/s. The original growth curve is retained for stages 0–5; shake and shrink speeds remain unchanged.


v0.15: adds one floating ASCII reaction label per aquarium event. Meal-stage vocabulary, alarm at final growth, AAAH at peak, pop at shrink and phew at recovery. Fixed 5x7 glyphs, independent upward drift and RGB565 fade to black. New events replace earlier labels; short peak transitions may truncate them. Other animation and growth parameters unchanged.


v0.16: peak shake lasts 1.1 s; final growth takes 0.25 s from the actual scale at the sixth meal (up to one simulation tick of quantization). Reaction letters use 8x11 pixel glyphs, with smaller 4x6 stars raised 5 pixels and separated by 3 pixels. Label bounds account for the new layout. Other scenes unchanged.


v0.17: peak shake lasts 1.2 s. Seaweed glyphs are 12x14 pixels (previously 9x13), with unchanged root positions, segment spacing, segment counts and sway. Other animation behavior unchanged.


v0.18: all ASCII scenes (Aquarium, Rain, Cross) use a shared anti-aliased coverage renderer. Four prefiltered glyph atlas levels, 5x7 through 40x56, 4-bit alpha, bilinear sampling and RGB565 blending. Glyph masks generated offline from DejaVu Sans Mono Bold (license included). No runtime font library or full framebuffer. Existing animation geometry, timing and display driver preserved.


v0.19: pre-mirror aquarium reaction labels only (character placement and glyph sampling) to compensate for the observed optical horizontal reflection. Other glyphs and scenes retain their existing orientation.


v0.20: slightly enlarge fish mouth, eye and both tail glyphs. Glyph spacing and mouth position adapt to the updated proportions; fish bubble scale remains relative to eye size. Other settings and scenes unchanged.


v0.21: enlarge mouth to 0.95 and tail glyphs to 1.15 and 1.10; eye and body ratios unchanged.


v0.22: enlarge mouth from 0.95 to 1.10 and reduce the two internal body gaps from 1.0 to 0.35 unscaled pixels. Other glyph sizes, gaps, behavior and scenes are unchanged. Mouth targeting uses the same updated layout.

## v0.23
Mouth ratio 1.45; signed body cell spacing -1.25 for the two internal gaps. Aquarium prints its version at scene entry.


## v0.24
Peak scale 5.7; prior growth targets retained. Mouth ratio 1.25. Floor bubble attempts every 1.6-3 seconds, cap 5. Food glyph scale 1.0-1.85. Other behavior unchanged.

## v0.25
Mouth swims with a 2 px vertical sinusoidal sway, shared by rendering, feeding and bubble emission. Peak shake remains unchanged.


## v0.26
Eye uses x during shrink, @ during peak shake, and o after recovery. Other behavior unchanged.


## v0.27
Eye adds independent vertical sway of 1.5 px at 7 rad/s with phase 0.3 rad in all eye states. Existing peak shake is preserved.

## v0.28
After shrinking to base size, the fish remains unconscious for 0.8 seconds with x eyes, pauses swimming and feeding, and then wakes with o eyes and *phew...*. Ambient motion and breathing continue.


## v0.29
Unconscious duration 0.3 s. Plant glyph scale 2.9 horizontal / 2.2 vertical; segment count and spacing unchanged. Floor bubble scale 1.15-1.85; emission timing and fish bubbles unchanged.

## v0.31 (based on v0.29)
Food spawns every 25–37 seconds (first after 30 seconds), targeting a roughly five-minute average peak-growth cycle. All other behavior remains unchanged; the centre plant from v0.30 is not included. Host simulation with 12 seeds at 25 ms per update measured about 297 seconds per cycle on average; actual device timing varies.


## v0.32 (fast-food test)
After shrinking, the fish keeps x eyes and drifts downward until its glyph cells touch the bottom. Horizontal sinusoidal sway (16 px), alternating body tilt via glyph positions, and downward acceleration capped at 36 px/s. No feeding or active steering during the fall. Wakes on contact with phew. Food timing restored to v0.29 (2.8–4.2 s, first after 1.5 s). Other scenes unchanged.


## v0.33
Food spawn attempts every 12-15 seconds; first attempt remains after 1.5 seconds. Leaf-fall recovery and all other behavior unchanged.

## v0.34 experimental IMU aquarium
- MPU6050-compatible I2C: SDA 32, SCL 33, address 0x68; uses Arduino Wire only. Hold the device in its usual upright viewing orientation when entering Aquarium, so the first valid acceleration sample establishes zero roll. Tilt smoothly to test; Serial Monitor at 115200 prints acceleration and roll about every two seconds when samples are valid.
- Config.h: AQUARIUM_IMU_X_AXIS / AQUARIUM_IMU_Y_AXIS choose the two sensor axes in the display plane (0=X, 1=Y, 2=Z). AQUARIUM_IMU_SIGN reverses the response if necessary. Mount orientation and optical reflection have not been verified on hardware. Re-enter Aquarium after changing orientation settings or to re-zero while upright.
- The physics uses a gravity-aligned coordinate basis and fixed screen edges, not a rotated full framebuffer. Food falls down; bubbles rise; fish swims horizontally relative to gravity; unconscious fish falls toward the gravitational bottom. Plants stay anchored to their original roots and bend toward up, constrained by the tank edges. Glyphs use rotated alpha coverage in the existing strip renderer.
- The accelerometer estimate is smoothed; near face-up/down (weak in-plane gravity) or strong linear acceleration, the last valid roll is retained. This is a 2D approximation, not a full 3D fluid or gyro-fusion simulation. If IMU initialization fails, the scene uses normal gravity.
- Food cadence remains 12–15 seconds (v0.33); all other scenes unchanged. Host stub simulation only; ESP32 build, actual orientation, optical reflection and FPS remain unverified.

## v0.35 — boot IMU reference
MPU initialization and zero-roll reference now happen once in setup(), before display and worker initialization. Hold the device upright and still at power-on. The reference is averaged over 20 samples (15 ms interval); invalid or inconsistent samples cause normal-gravity fallback until reboot. Entering Aquarium reads current tilt against the retained boot reference immediately; scene switches never re-zero the IMU. Sensor readings are otherwise only polled in Aquarium. Food and all other animation parameters unchanged.

## v0.36 IMU diagnostics
Boot logs report bus, WHO_AM_I, raw acceleration and valid sample count. Aquarium entry repeats the status, even on failure. If projection is invalid, inspect the raw axes and choose the physical screen-plane axes in Config.h. No automatic axis guessing.

## v0.37 IMU axis correction
Measured upright acceleration (0.049,-0.016,1.079) g indicates Z is the dominant vertical sensor axis. Default screen plane is now XZ; YZ remains an alternative if physical left/right tilt primarily changes Y. Change AQUARIUM_IMU_X_AXIS to 1 for YZ, and flip AQUARIUM_IMU_SIGN if the response is reversed. Runtime diagnostics show both candidate angles. Boot calibration and all animation parameters are otherwise unchanged.

## v0.38 IMU fusion
Boot calibration includes gyro bias (hold upright and still for about 1 second). Reads accel and gyro in a single burst. Two complementary roll filters use wrapped angle errors; auto axis uses dominant angular velocity with hysteresis. Auto detection is heuristic: for a known mounting set AQUARIUM_IMU_AUTO_AXIS=false and select XZ or YZ in Config.h. Flip SIGN if the optical direction is reversed. Serial reports active axes, gyro, and both raw candidate angles every 0.5 s in Aquarium. Food unchanged (12–15 s).


## v0.39
Reverse AQUARIUM_IMU_SIGN to -1.f to compensate for observed reversed left/right tilt. Other settings unchanged.

## v0.40 — fixed roll axis
Disable automatic XZ/YZ switching to prevent front/back tilt from being treated as screen roll. Default fixed XZ plane (gyro Y), with the v0.39 sign compensation retained. If actual left/right motion is on YZ, set AQUARIUM_IMU_X_AXIS=1 in Config.h and verify SIGN. Boot upright calibration and 65 ms fusion remain unchanged. Physical mounting axis is not yet verified.

## v0.41 — tilt navigation
IMU polling now runs once per main-loop iteration for every scene, before the worker is dispatched. Aquarium consumes the shared fused roll without another I2C read. Hold corrected roll above +35 degrees for previous, below -35 degrees for next, for 1000 ms continuously. Return within 15 degrees of upright to re-arm; no repeat while held. Serial n/p remains available. Reverse NAV_POSITIVE_CHANGE if physical left/right navigation is reversed. Fixed roll axis and aquarium gravity retained. Hardware direction and timing require device verification.


## v0.42 - independent pitch navigation
Aquarium roll uses YZ (gyro X); navigation uses XZ (gyro Y), based on reported physical orientation. Both filters are updated from one IMU read. Hold front/back tilt beyond 35 degrees for 2000 ms, return within 15 degrees to re-arm. NAV_IMU_SIGN or NAV_POSITIVE_CHANGE can reverse navigation without changing aquarium gravity. Verify physical axis and direction on hardware. Food unchanged.

## v0.43 — repeat pitch navigation with roll guard
Hold front/back pitch at least 35 degrees with absolute roll at most 15 degrees for 2 seconds per switch. Continued valid hold repeats every 2 seconds; leaving either threshold, changing direction, or an invalid IMU sample resets the hold. No upright re-arm required. Both angles use the existing shared IMU poll. Aquarium physics and food cadence unchanged. Hardware verification pending.

## v0.44 — faster navigation and optical rain correction
Pitch navigation repeats every 1500 ms while pitch is at least 35 degrees and absolute roll is at most 15 degrees. ASCII Rain mirrors individual glyphs horizontally before optical reflection; random column layout and fall direction are unchanged. Hardware verification pending.

### v0.45 - Wi-Fi settings and boot console
- Sixth page: WiFi Settings. Opens a password-protected ESP32 SoftAP with a fixed eight-digit password (v0.66: 12345678). Connect to the displayed SSID, then browse to the displayed AP IP (normally http://192.168.4.1). Browser HTTP Basic login: user `ecube`, password same as AP. The AP and webserver close when leaving this page. Saved router credentials are used in STA mode at boot and remain active while animations run. If no credentials are configured, Wi-Fi is off outside settings. HTTP is local, not HTTPS; do not expose the settings server to the internet.
- Web form configures 2.4 GHz router SSID/password, animation ordering, enabled animations and boot default. Settings saved in NVS (not encrypted by this firmware). At least one animation must be enabled and the boot default must be enabled. Settings page is always last and cannot be disabled to prevent lockout. Empty password keeps existing password for same SSID; use clear checkbox for open networks. A new SSID clears the old password.
- Boot console draws initialization status as each step completes and holds the final screen for one second before starting the configured animation. Keep device upright during IMU calibration. Text is mirrored for prism viewing. Display initialization must succeed before any on-screen logs are possible.
- Existing 1.5s pitch navigation, roll guard, serial navigation and animation sources preserved. Wi-Fi can reduce free heap and frame rate; check on hardware with Lenia. No OTA implemented yet.
- This revision is source-integrated and ZIP-checked, not compiled with the ESP32 SDK or tested on hardware.

### v0.46 — delayed open setup AP
- Settings page shows only RUNNING... for the first 2000 ms; leaving before then never starts the setup AP or HTTP server. After the dwell, open SSID ECUBE (no AP password or HTTP login), and display only SSID and actual AP IP, centered and prism-compensated. Failure is reported instead of displaying an unusable IP.
- Existing saved router STA behavior remains unchanged. Web management is restricted to requests addressed to the AP interface; the form includes a per-session token. Anyone connected to the open AP can change settings, so leave the page when finished. HTTP is not encrypted.
- Existing boot console and animations unchanged. Source and ZIP checked; ESP32 build and device testing pending.

### v0.47 — AP only, STA disabled
- Wi-Fi is off at boot and outside the settings page. The open ECUBE AP and HTTP server start only after the existing two-second dwell; leaving shuts both down and turns Wi-Fi off.
- Router credentials remain editable and stored in NVS for future features, but no station connection is attempted, including after saving. The web form reports STA disabled. Existing animation settings remain compatible.
- Source and ZIP checked; ESP32 compilation and hardware tests pending.

## v0.48 AP restart diagnostic
Logs reset reason and AP startup stages, checks mode result and limits AP clients to two; requests lower TX power after mode starts. AP remains open and STA disabled. RF power reduction cannot prevent resets during initial WiFi.mode. Hardware validation pending.

## v0.49 low-load AP startup and idle timeout
- Static settings page: render only when text changes; simulation worker remains blocked and SPI DMA is idle before AP startup.
- After 2 s dwell, turn off active-low backlight, request 80 MHz CPU, wait 100 ms, start AP and reduce TX power as in v0.48. Restore backlight after startup; retain lower CPU frequency until leaving page, restore original frequency on exit/failure.
- AP open SSID ECUBE, STA off. After 30 s continuously without an associated station, advance to next enabled scene. Association cancels timer; last disconnection starts new timer. Failed startup displays WIFI ERROR for 2 s, then advances. Brownout reset cannot be caught by this error handler.
- Hardware and full Arduino build not verified; if brownout persists, check USB supply and regulator.


## v0.50 aquarium food cadence
- Food spawn attempts every 8-12 seconds (mean 10 s); first attempt and all other behavior unchanged.
- ESP32 build and hardware behavior not tested.

## v0.51
- Separate animation and router Wi-Fi web pages, with independent save actions.
- All five animations enabled; legacy enable masks ignored on load. Existing order, boot default and credentials retained.
- Wi-Fi settings fixed at physical page 2; animation order occupies pages 1 and 3–6. STA stays disabled.


### v0.52
- Responsive offline dark theme for both web settings pages, active navigation and fixed-slot styling. No external assets. Existing form fields and endpoints unchanged.


## v0.53
- Enlarged mirrored LCD boot console text (up to 9 x 15, 21 px line pitch, width fitted).
- Enlarged Wi-Fi LCD SSID (22 x 32), IP (16 x 24), and RUNNING/ERROR (17 x 25, width fitted). Web UI and network behavior unchanged.


### v0.54
After the boot log and its one-second hold, show a centered, mirrored-compensated typewriter signature: ECUBE / by  rika2045p. Hold the completed signature for one second before the default scene. Other behavior unchanged.

### v0.55
Keep the typewriter signature and one-second hold, then fade both rows to black together over 2.2 seconds using smoothstep brightness. Hold black for 150 ms before the default scene. No extra framebuffer. ESP32 build and hardware test pending.

### v0.56
- Added Boids: 64 agents with separation, alignment, cohesion, toroidal boundaries and antialiased cyan arrowheads. Pairwise simulation uses the existing worker; snapshot geometry is rendered in DMA strips.
- Six configurable animations, Wi-Fi still fixed at page 2. Boids is appended by default; existing cfg1 settings migrate in RAM and are saved as cfg2 on the next save.

## v0.57
- AP starts after 3 seconds on page 2; idle timeout unchanged.
- System settings (formerly Wi-Fi settings, same /wifi route): router credentials, performance 240 MHz (default) or low heat 160 MHz with 24 FPS cap, brightness 0–100% via active-low GPIO5 LEDC PWM at 5 kHz.
- AP retains temporary 80 MHz policy; selected power mode restored upon leaving. Brightness applies on save and persists; 0% turns off animation backlight, AP page temporarily uses 15% for recovery.
- NVS cfg3 migrates cfg2/cfg1. STA still disabled.

## v0.58
- Removed Boids source and registry entry; five animations plus Wi-Fi page 2.
- NVS cfg4 migrates cfg3/cfg2/cfg1, preserving remaining order, credentials, power and brightness (where stored). If Boids was the boot default, select the first remaining animation.
- Other behavior unchanged.

## Current scene set

Lenia, Terrain and Cross have been removed. Four animations remain: ASCII Rain, ASCII Aquarium V2, ASCII Christmas and ASCII Snow Globe. Wi-Fi Settings stays at position 2. NVS cfg7 migrates surviving scene order and default from older layouts, preserving router credentials and power/brightness. If the previous default was removed, the first remaining scene becomes the default. Earlier scene descriptions above are historical.
