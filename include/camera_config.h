#ifndef CAMERA_CONFIG_H
#define CAMERA_CONFIG_H

// ============================================================================
// ESP32-S3-WROOM-1 N16R8 Dual USB-C — Internal FPC Camera Pinout (DVP 8-bit)
// ============================================================================
// Verified against esp32-camera (CAMERA_MODEL_ESP32S3_EYE / FREENOVE_ESP32S3_CAM)
// and ESP32-S3-CAM N16R8 Dual USB-C schematic.
// Compatible with OmniVision OV5640 (5 MP DVP, 24-pin 0.5mm FPC, 3.3V/2.8V/1.5V
// regulated on-board) and OV2640.

#define CAM_PIN_PWDN    -1
#define CAM_PIN_RESET   -1
#define CAM_PIN_XCLK    15
#define CAM_PIN_SIOD     4   // SCCB SDA
#define CAM_PIN_SIOC     5   // SCCB SCL

#define CAM_PIN_Y9      16   // D7
#define CAM_PIN_Y8      17   // D6
#define CAM_PIN_Y7      18   // D5
#define CAM_PIN_Y6      12   // D4
#define CAM_PIN_Y5      10   // D3
#define CAM_PIN_Y4       8   // D2
#define CAM_PIN_Y3       9   // D1
#define CAM_PIN_Y2      11   // D0

#define CAM_PIN_VSYNC    6
#define CAM_PIN_HREF     7
#define CAM_PIN_PCLK    13

// Default camera clock & geometry
#ifndef CAM_XCLK_FREQ_HZ
#define CAM_XCLK_FREQ_HZ 20000000
#endif

// ============================================================================
// Conflict-Free TFT SPI Pinout for Simultaneous Camera + TFT Operation
// ============================================================================
// Because the FPC camera hardwires GPIO9 (Y3), GPIO10 (Y5), GPIO11 (Y2),
// GPIO12 (Y6), and GPIO13 (PCLK), simultaneous Camera + TFT mode moves ONLY
// those conflicting TFT jumpers to 100% free GPIOs on the right header while
// preserving TFT_RST on GPIO14, VCC=3V3, LED=3V3, and GND=GND.
//
// Avoided GPIOs:
//   - Camera FPC: 4..13, 15..18
//   - Octal PSRAM: 35, 36, 37
//   - Boot strapping: 0, 3, 45, 46
//   - Native USB OTG: 19, 20
//   - UART0 Serial: 43, 44
//   - Onboard SD_MMC: 38, 39, 40 | RGB LED: 48 | Status LED: 2

#define CAM_TFT_CS      21   // Right header pos 17 (was GPIO10)
#define CAM_TFT_DC      47   // Right header pos 16 (was GPIO9)
#define CAM_TFT_RST     14   // Left header pos 19  (UNCHANGED!)
#define CAM_TFT_MOSI    41   // Right header pos 06 (was GPIO11)
#define CAM_TFT_SCLK    42   // Right header pos 05 (was GPIO12)
#define CAM_TFT_MISO     1   // Right header pos 03 (optional, was GPIO13)

#ifndef CAM_TFT_SPI_FREQ
#define CAM_TFT_SPI_FREQ 40000000
#endif

// Compile-time safety guard: NEVER allow Camera + TFT GPIO overlap
#if defined(FIRMWARE_MODE_CAMERA_TFT) && FIRMWARE_MODE_CAMERA_TFT
constexpr bool isCameraPin(int pin) {
    return (pin == CAM_PIN_XCLK  || pin == CAM_PIN_SIOD || pin == CAM_PIN_SIOC ||
            pin == CAM_PIN_VSYNC || pin == CAM_PIN_HREF || pin == CAM_PIN_PCLK ||
            pin == CAM_PIN_Y2    || pin == CAM_PIN_Y3   || pin == CAM_PIN_Y4   ||
            pin == CAM_PIN_Y5    || pin == CAM_PIN_Y6   || pin == CAM_PIN_Y7   ||
            pin == CAM_PIN_Y8    || pin == CAM_PIN_Y9);
}

static_assert(!isCameraPin(CAM_TFT_CS),   "GPIO conflict: CAM_TFT_CS overlaps camera FPC!");
static_assert(!isCameraPin(CAM_TFT_DC),   "GPIO conflict: CAM_TFT_DC overlaps camera FPC!");
static_assert(!isCameraPin(CAM_TFT_RST),  "GPIO conflict: CAM_TFT_RST overlaps camera FPC!");
static_assert(!isCameraPin(CAM_TFT_MOSI), "GPIO conflict: CAM_TFT_MOSI overlaps camera FPC!");
static_assert(!isCameraPin(CAM_TFT_SCLK), "GPIO conflict: CAM_TFT_SCLK overlaps camera FPC!");
static_assert(!isCameraPin(CAM_TFT_MISO), "GPIO conflict: CAM_TFT_MISO overlaps camera FPC!");
#endif

#endif // CAMERA_CONFIG_H
