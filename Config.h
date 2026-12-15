#pragma once
// Set to verified physical button GPIO. -1 disables it; serial n/p always works.
constexpr int BUTTON_GPIO=-1;
constexpr bool BUTTON_ACTIVE_LOW=true;
// Internal pull-up/down. Disable if board provides its own bias or pin lacks pull support.
constexpr bool BUTTON_INTERNAL_PULL=true;
// IMU axes are board-mount dependent. Default XZ based on measured upright gravity along sensor Z.
// Hold ECUBE upright at power-on. If tilt is reversed, flip SIGN.
// If screen plane is XZ or YZ, choose the matching pair (0=X, 1=Y, 2=Z).
constexpr int AQUARIUM_IMU_X_AXIS=1, AQUARIUM_IMU_Y_AXIS=2;
constexpr float AQUARIUM_IMU_SIGN=-1.f;
// Lock to the physical screen plane: never switch axes in response to pitch.
// XZ is the initial mounting assumption; use X_AXIS=1 for YZ if needed.
constexpr bool AQUARIUM_IMU_AUTO_AXIS=false;
constexpr float AQUARIUM_IMU_TAU=.065f;

// Navigation uses the other plane (XZ) independently of aquarium roll (YZ).
constexpr int NAV_IMU_X_AXIS=0;
constexpr float NAV_IMU_SIGN=1.f;
// Positive corrected pitch selects previous; verify physical front/back on hardware.
constexpr float NAV_TILT_DEG=35.f, NAV_MAX_ROLL_DEG=15.f;
constexpr unsigned long NAV_HOLD_MS=1500;
constexpr int NAV_POSITIVE_CHANGE=-1;

constexpr uint32_t SETTINGS_AP_IDLE_MS=30000;
constexpr uint32_t SETTINGS_AP_ERROR_MS=2000;

constexpr uint32_t SETTINGS_AP_START_MS=3000;
constexpr uint32_t LOW_HEAT_FRAME_US=41667; // 24 FPS cap
