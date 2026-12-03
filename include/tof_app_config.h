#ifndef TOF_APP_CONFIG_H
#define TOF_APP_CONFIG_H

#include <Arduino.h>

// ============================================================================
// Firmware 9: ILI9341 Standard + Sensor ToF VL53L0X / VL53L1X (Rebuilt Clean)
// ============================================================================
// Display pinout: IDENTICAL to working Profile 1 (1. ILI9341 Standard)
#define TOF_TFT_CS       10
#define TOF_TFT_DC        9
#define TOF_TFT_RST      14
#define TOF_TFT_MOSI     11
#define TOF_TFT_MISO     13
#define TOF_TFT_SCLK     12
#define TOF_TFT_SPI_HZ   10000000UL

// Display orientation & color order recovered from working Profile 1:
// Native320x240ILI9341: rot 1 (MADCTL 0x20, RGB) -> Portrait 240x320 full-screen
#define TOF_TFT_ROTATION 1
#define TOF_TFT_BGR      0
#define TOF_TFT_INVERT   0

// Sensor ToF I2C pinout (explicit GPIOs, 3.3 V, 100 kHz, default address 0x29)
// Module pins GPIO1 and XSHUT are NOT connected.
#define TOF_I2C_SDA      1
#define TOF_I2C_SCL      2
#define TOF_I2C_ADDR     0x29
#define TOF_I2C_FREQ_HZ  100000UL

// Presence detection hysteresis (cm)
#define TOF_PRESENCE_ON_CM   60.0f
#define TOF_PRESENCE_OFF_CM  65.0f

// Non-blocking cadence (ms)
#define TOF_MEASURE_INTERVAL_MS    150UL
#define TOF_RECONNECT_INTERVAL_MS  3000UL
#define TOF_SERIAL_LOG_INTERVAL_MS 1000UL

// Visual identity palette (RGB565 exact conversions)
static constexpr uint16_t TOF_COL_BG          = 0x10C4; // #151A23
static constexpr uint16_t TOF_COL_CARD        = 0x2167; // #202C39
static constexpr uint16_t TOF_COL_TEXT        = 0xF7BF; // #F5F7FA
static constexpr uint16_t TOF_COL_SUBTEXT     = 0x9D78; // #9DAEC1
static constexpr uint16_t TOF_COL_ACTIVE      = 0x4EF0; // #4ADE80
static constexpr uint16_t TOF_COL_INACTIVE    = 0x320A; // #344254
static constexpr uint16_t TOF_COL_PRESENT_BG  = 0x11C5; // #173B2B
static constexpr uint16_t TOF_COL_WARN        = 0xFDE4; // #FBBF24
static constexpr uint16_t TOF_COL_ERROR       = 0xEA28; // #EF4444
static constexpr uint16_t TOF_COL_CLEAR_ACC   = 0x3DFB; // #38BDF8
static constexpr uint16_t TOF_COL_CLEAR_BG    = 0x1188; // dark slate-blue
static constexpr uint16_t TOF_COL_ERROR_BG    = 0x3882; // dark crimson

#endif // TOF_APP_CONFIG_H
