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

// SD is optional and disabled until physical wiring has been verified.
// Uses HSPI, not the display's SPI3 bus (LCD has no CS). Set all four pins.
#define ECUBE_LUA_SD_ENABLED 0
#if ECUBE_LUA_SD_ENABLED
#define ECUBE_SD_SCLK -1
#define ECUBE_SD_MISO -1
#define ECUBE_SD_MOSI -1
#define ECUBE_SD_CS -1
constexpr bool sdPinSafe(int p){return p>=0&&p<=39&&p!=2&&p!=4&&p!=5&&p!=18&&p!=23&&p!=32&&p!=33&&(p<6||p>11);}
static_assert(sdPinSafe(ECUBE_SD_SCLK)&&sdPinSafe(ECUBE_SD_MISO)&&sdPinSafe(ECUBE_SD_MOSI)&&sdPinSafe(ECUBE_SD_CS),"Configure verified non-LCD/non-IMU/non-flash SD pins");
static_assert(ECUBE_SD_SCLK<34&&ECUBE_SD_MOSI<34&&ECUBE_SD_CS<34,"SD output pins must be output-capable");
static_assert(ECUBE_SD_SCLK!=ECUBE_SD_MISO&&ECUBE_SD_SCLK!=ECUBE_SD_MOSI&&ECUBE_SD_SCLK!=ECUBE_SD_CS&&ECUBE_SD_MISO!=ECUBE_SD_MOSI&&ECUBE_SD_MISO!=ECUBE_SD_CS&&ECUBE_SD_MOSI!=ECUBE_SD_CS,"SD pins must be distinct");
#endif
