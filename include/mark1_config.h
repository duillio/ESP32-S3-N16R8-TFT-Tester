#ifndef MARK1_CONFIG_H
#define MARK1_CONFIG_H

#include <Arduino.h>

// ============================================================================
// Project Mark I — Firmware 11: Smiley + ToF + Voice (MAX98357A) + Wi-Fi + Web
// ============================================================================
// Mandatory Display ILI9341 pinout (preserved from Firmware 1/10)
#define M1_TFT_CS       10
#define M1_TFT_DC        9
#define M1_TFT_RST      14
#define M1_TFT_MOSI     11
#define M1_TFT_MISO     13
#define M1_TFT_SCLK     12
#define M1_TFT_SPI_HZ   10000000UL

// Mandatory ToF Sensor I2C pinout (VL53L0X / VL53L1X)
#define M1_I2C_SDA       1
#define M1_I2C_SCL       2
#define M1_I2C_ADDR      0x29
#define M1_I2C_FREQ_HZ   100000UL

// Mandatory MAX98357A I2S pinout (LRC=5, BCLK=4, DIN=6, VIN=5V separate rail)
#define M1_I2S_BCLK      4
#define M1_I2S_LRC       5
#define M1_I2S_DOUT      6
#define M1_AUDIO_RATE    24000UL

// Limits & Queue sizing
#define M1_MAX_TEXT_LEN    500
#define M1_QUEUE_CAPACITY  4
#define M1_HISTORY_MAX     10
#define M1_HOSTNAME        "mark-i"
#define M1_SETUP_AP_SSID   "Mark-I-Setup"

enum Mark1State : uint8_t {
    MARK1_ALONE = 0,
    MARK1_HAPPY,
    MARK1_PROCESSING,
    MARK1_SPEAKING,
    MARK1_AUDIO_ERROR
};

struct Mark1Config {
    char  wifiSsid[33];
    char  wifiPass[65];       // Stored only in local NVS — NEVER hardcoded or returned by API
    char  ttsUrl[128];        // e.g. http://192.168.0.100:8080/tts
    char  voice[48];          // e.g. pt_BR-faber-medium or pt-BR-FranciscaNeural
    char  greetText[128];
    char  apiToken[48];       // Optional local REST API token (never returned by GET)
    uint8_t volume;           // 0..100
    float   speed;            // 0.7..1.4
    float   presenceCm;       // default 60.0 (hysteresis +5 cm)
    uint8_t aloneReturnSec;   // delay before returning to ALONE
    bool    autoGreet;
    bool    animMouth;
    bool    animEyes;
};

struct Mark1SensorSnapshot {
    bool     ready;
    bool     valid;
    bool     outOfRange;
    bool     presence;
    uint16_t rawMm;
    float    distanceCm;
    float    maxRangeCm;
    char     modelName[20];
};

#endif // MARK1_CONFIG_H
