#ifndef HARDWARE_CONFIG_H
#define HARDWARE_CONFIG_H

// ============================================================================
// ESP32-S3-WROOM-1 (N16R8) + 2.4" TFT SPI 240x320 V1.2 Hardware Configuration
// ============================================================================
// Mandatory pinout — DO NOT modify without technical justification.
// Reserved / avoided GPIOs on ESP32-S3 N16R8:
//   - GPIO35, GPIO36, GPIO37: Reserved for Octal SPI PSRAM (8 MB)
//   - GPIO0, GPIO3, GPIO45, GPIO46: Boot strapping pins
//   - GPIO19, GPIO20: Native USB D- / D+
//   - GPIO43, GPIO44: UART0 TX / RX
//   - Logic level: 3.3 V strictly (do NOT apply 5 V to GPIOs)

// Display geometry (portrait native)
#define TFT_WIDTH  240
#define TFT_HEIGHT 320

// Display SPI & control pins
#define TFT_CS     10
#define TFT_DC      9
#define TFT_RST    14
#define TFT_MOSI   11
#define TFT_MISO   13
#define TFT_SCLK   12

// Optional XPT2046 Touchscreen (shares SPI bus with independent CS)
#define TOUCH_CS   16
#define TOUCH_IRQ  17

// Optional microSD Card Reader (shares SPI bus with independent CS)
#define SD_CS      18

// Onboard indicators (informational, not required for TFT)
#define BOARD_STATUS_LED_PIN 2
#define BOARD_RGB_LED_PIN    48

// Default SPI frequency (can be overridden by build flags or serial commands)
#ifndef TFT_SPI_FREQUENCY
#define TFT_SPI_FREQUENCY 10000000
#endif

// Safe SPI frequencies for peripheral sharing
#define TOUCH_SPI_FREQUENCY 2000000
#define SD_SPI_FREQUENCY    4000000

// Serial Monitor baud rate
#define SERIAL_BAUD_RATE 115200

#endif // HARDWARE_CONFIG_H
