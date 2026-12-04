#ifndef FIRMWARE_CONFIG_H
#define FIRMWARE_CONFIG_H

#include <Arduino.h>

// Semantic firmware version
#define FIRMWARE_VERSION      "2.5.1"
#define FIRMWARE_PROJECT_NAME "ESP32-S3 TFT Diagnostic"

// Driver selection via build flags
// Supported:
//   DRIVER_ILI9341 (default)
//   DRIVER_ST7789  (experimental)
#if !defined(DRIVER_ILI9341) && !defined(DRIVER_ST7789)
#define DRIVER_ILI9341 1
#endif

#ifndef PROFILE_NAME
#define PROFILE_NAME "ILI9341 Standard"
#endif

#ifndef PROFILE_ID
#define PROFILE_ID "standard"
#endif

#ifndef DEFAULT_INVERT_COLORS
#define DEFAULT_INVERT_COLORS 0
#endif

#ifndef DEFAULT_BGR_MODE
#define DEFAULT_BGR_MODE 1
#endif

#ifndef DEFAULT_ROTATION
#define DEFAULT_ROTATION 1
#endif

#ifndef SAFE_MODE_TIMING
#define SAFE_MODE_TIMING 0
#endif

#ifndef ENABLE_FULL_DIAGNOSTIC
#define ENABLE_FULL_DIAGNOSTIC 0
#endif

// Timing configuration
#if SAFE_MODE_TIMING
#define TFT_RESET_LOW_MS   100
#define TFT_RESET_HIGH_MS  200
#define TFT_INIT_DELAY_MS  150
#else
#define TFT_RESET_LOW_MS    25
#define TFT_RESET_HIGH_MS  120
#define TFT_INIT_DELAY_MS   50
#endif

// Auto-loop dwell times (milliseconds)
#define SOLID_COLOR_DWELL_MS 2000
#define TEST_SCREEN_DWELL_MS 4500
#define DASHBOARD_DWELL_MS   6000

// Diagnostic state shared across modules
struct DiagnosticState {
    bool     initSent;
    bool     misoReadConfirmed;
    bool     invertColors;
    bool     bgrMode;
    bool     autoLoopEnabled;
    bool     touchDetected;
    bool     sdDetected;
    uint8_t  currentRotation;
    uint32_t spiFrequencyHz;
    uint32_t lastFillTimeMs;
    float    lastFps;
    uint32_t cycleCount;
    uint8_t  regRddid[4];
    uint8_t  regId4[4];
    uint8_t  regPowerMode;
    uint8_t  regMadctl;
    uint8_t  regPixFmt;
    uint8_t  regSelfDiag;
    char     detectedController[32];
};

extern DiagnosticState gDiagState;

#endif // FIRMWARE_CONFIG_H
