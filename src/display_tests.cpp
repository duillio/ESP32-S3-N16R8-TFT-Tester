#include "display_tests.h"
#include "hardware_config.h"
#include "firmware_config.h"
#include "hardware_diagnostics.h"
#include "serial_commands.h"
#include "touch_tests.h"
#include "sd_tests.h"

#if defined(DRIVER_ST7789) && DRIVER_ST7789
#include <Adafruit_ST7789.h>
static Adafruit_ST7789 gDisplay(&gTftSpi, TFT_CS, TFT_DC, TFT_RST);
#elif defined(PANEL_NATIVE_320X240) && PANEL_NATIVE_320X240
#include <Adafruit_ILI9341.h>
class Native320x240ILI9341 : public Adafruit_ILI9341 {
public:
    using Adafruit_ILI9341::Adafruit_ILI9341;
    void setRotation(uint8_t m) override {
        Adafruit_ILI9341::setRotation(m);
        // Panel has 320x240 active geometry in rot 0/2 (MV=0) and 240x320 in rot 1/3 (MV=1)
        if ((rotation & 1) == 0) {
            _width  = 320;
            _height = 240;
        } else {
            _width  = 240;
            _height = 320;
        }
    }
};
static Native320x240ILI9341 gDisplay(&gTftSpi, TFT_DC, TFT_CS, TFT_RST);
#else
#include <Adafruit_ILI9341.h>
static Adafruit_ILI9341 gDisplay(&gTftSpi, TFT_DC, TFT_CS, TFT_RST);
#endif

// Standard RGB565 palette
static constexpr uint16_t C_BLACK     = 0x0000;
static constexpr uint16_t C_WHITE     = 0xFFFF;
static constexpr uint16_t C_RED       = 0xF800;
static constexpr uint16_t C_GREEN     = 0x07E0;
static constexpr uint16_t C_BLUE      = 0x001F;
static constexpr uint16_t C_YELLOW    = 0xFFE0;
static constexpr uint16_t C_CYAN      = 0x07FF;
static constexpr uint16_t C_MAGENTA   = 0xF81F;
static constexpr uint16_t C_ORANGE    = 0xFD20;
static constexpr uint16_t C_DARK_BG   = 0x0841; // #08080A dark slate
static constexpr uint16_t C_CARD_BG   = 0x10A3; // #101418 card surface
static constexpr uint16_t C_BORDER    = 0x2966; // #282C30 subtle border
static constexpr uint16_t C_MUTED     = 0x8410; // #808080 muted label
static constexpr uint16_t C_ACCENT    = 0x05FF; // bright sky cyan
static constexpr uint16_t C_OK_GREEN  = 0x2E8B; // emerald green
static constexpr uint16_t C_WARN_AMB  = 0xFD60; // amber warning

static uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
    return ((uint16_t)(r & 0xF8) << 8) | ((uint16_t)(g & 0xFC) << 3) | (b >> 3);
}

Adafruit_GFX* getDisplayGfx() {
    return &gDisplay;
}

bool responsiveDelay(uint32_t ms) {
    uint32_t start = millis();
    while (millis() - start < ms) {
        if (processSerialCommands()) {
            return true; // interrupted by user serial command
        }
        delay(5);
    }
    return false;
}

static void applyMadctlColorOrder() {
    uint8_t madctl = 0x00;
    // Rotation bits matching Adafruit_ILI9341::setRotation()
    switch (gDiagState.currentRotation & 0x03) {
        case 0: madctl = 0x40; break; // Portrait (MX)       -> 240x320
        case 1: madctl = 0x20; break; // Landscape (MV)      -> 320x240
        case 2: madctl = 0x80; break; // Portrait 180 (MY)   -> 240x320
        case 3: madctl = 0xE0; break; // Landscape 270 (MX|MY|MV) -> 320x240
    }
    if (gDiagState.bgrMode) {
        madctl |= 0x08; // BGR bit
    }
    gDisplay.sendCommand(0x36, &madctl, 1);
}

static void syncControllerFullWindow() {
    // Explicitly program CASET (0x2A) and PASET (0x2B) to match logical width/height,
    // ensuring hardware address bounds are always in sync after reset or rotation.
    uint16_t maxX = (uint16_t)(gDisplay.width() - 1);
    uint16_t maxY = (uint16_t)(gDisplay.height() - 1);
    uint8_t colData[4] = { 0x00, 0x00, (uint8_t)(maxX >> 8), (uint8_t)(maxX & 0xFF) };
    uint8_t rowData[4] = { 0x00, 0x00, (uint8_t)(maxY >> 8), (uint8_t)(maxY & 0xFF) };
    gDisplay.sendCommand(0x2A, colData, 4);
    gDisplay.sendCommand(0x2B, rowData, 4);
}

static void applyIli9341DisplaySanityRegs() {
    // Fix Adafruit_ILI9341::begin() sending 1 byte instead of 2 bytes to VSCRSADD (0x37)
    // and ensure Normal Display Mode (0x13), RGB565 (0x3A=0x55), and full 320-line scroll area.
    const uint8_t pixFmt = 0x55;
    gDisplay.sendCommand(0x3A, &pixFmt, 1);

    // VSCRDEF (0x33): TFA=0, VSA=320 (0x0140), BFA=0
    const uint8_t vscrDef[6] = { 0x00, 0x00, 0x01, 0x40, 0x00, 0x00 };
    gDisplay.sendCommand(0x33, vscrDef, 6);

    // VSCRSADD (0x37): 2-byte vertical scroll start address = 0
    const uint8_t vscrAdd[2] = { 0x00, 0x00 };
    gDisplay.sendCommand(0x37, vscrAdd, 2);

    // NORON (0x13): Normal Display Mode On (disables any partial-area windowing)
    gDisplay.sendCommand(0x13);
    // DISPON (0x29): Ensure display output is enabled
    gDisplay.sendCommand(0x29);
}

bool initDisplayController(bool altSequence) {
    deselectAllSpiChipSelects();
    initSharedSpiBus();
    performDisplayHardwareReset();

    if (altSequence) {
        sendAlternativeInitSequence();
    }

#if defined(DRIVER_ST7789) && DRIVER_ST7789
    Serial.printf("[TFT] Initializing ST7789 (%dx%d) @ %lu Hz...\n",
                  TFT_WIDTH, TFT_HEIGHT, (unsigned long)gDiagState.spiFrequencyHz);
    gDisplay.init(TFT_WIDTH, TFT_HEIGHT);
    gDisplay.setSPISpeed(gDiagState.spiFrequencyHz);
#else
    Serial.printf("[TFT] Initializing ILI9341 (%dx%d) @ %lu Hz...\n",
                  TFT_WIDTH, TFT_HEIGHT, (unsigned long)gDiagState.spiFrequencyHz);
    gDisplay.begin(gDiagState.spiFrequencyHz);
    // Re-bind explicit FSPI pins (ss=-1) in case Adafruit_SPITFT::initSPI() called SPI.begin()
    gTftSpi.begin(TFT_SCLK, TFT_MISO, TFT_MOSI, -1);
    applyIli9341DisplaySanityRegs();
#endif

    delay(TFT_INIT_DELAY_MS);

    // Clear the full native 240x320 GRAM in portrait (rotation 0) first so no power-on
    // static remains in any bottom/edge rows before switching to landscape.
    gDiagState.currentRotation = 0;
    gDisplay.setRotation(0);
    applyMadctlColorOrder();
    syncControllerFullWindow();
    gDisplay.fillScreen(C_BLACK);

    // Switch to configured default orientation (Portrait 0 = 240x320 for standard)
    gDiagState.currentRotation = DEFAULT_ROTATION;
    gDisplay.setRotation(gDiagState.currentRotation);
    gDisplay.invertDisplay(gDiagState.invertColors);
    applyMadctlColorOrder();
    syncControllerFullWindow();

    gDiagState.initSent = true;
    Serial.println("[TFT] Initialization sequence sent");

    // Attempt optional MISO register read (never fails if MISO is unconnected)
    probeControllerRegisters();

    // Re-apply sanity regs, rotation, inversion, MADCTL, and address window after probing
#if !(defined(DRIVER_ST7789) && DRIVER_ST7789)
    applyIli9341DisplaySanityRegs();
#endif
    gDisplay.setRotation(gDiagState.currentRotation);
    gDisplay.invertDisplay(gDiagState.invertColors);
    applyMadctlColorOrder();
    syncControllerFullWindow();

    Serial.println("[STATUS] Awaiting visual confirmation");
    return true;
}

void setDisplaySpiFrequency(uint32_t freqHz) {
    gDiagState.spiFrequencyHz = freqHz;
    gDisplay.setSPISpeed(freqHz);
    Serial.printf("[SPI] Frequency updated to %.1f MHz (%lu Hz)\n",
                  freqHz / 1000000.0f, (unsigned long)freqHz);
}

void setDisplayInvert(bool inverted) {
    gDiagState.invertColors = inverted;
    gDisplay.invertDisplay(inverted);
    Serial.printf("[TFT] Color inversion: %s\n", inverted ? "ON" : "OFF");
}

void setDisplayBgrMode(bool bgr) {
    gDiagState.bgrMode = bgr;
    applyMadctlColorOrder();
    Serial.printf("[TFT] Color order set to: %s\n", bgr ? "BGR" : "RGB");
}

void setDisplayRotation(uint8_t rot) {
    gDiagState.currentRotation = rot & 0x03;
    gDisplay.setRotation(gDiagState.currentRotation);
    applyMadctlColorOrder();
    syncControllerFullWindow();
    Serial.printf("[TFT] Rotation set to %d deg (%dx%d)\n",
                  gDiagState.currentRotation * 90,
                  gDisplay.width(), gDisplay.height());
}

static void drawCenteredText(const char* text, int16_t y, uint8_t size, uint16_t color, uint16_t bg) {
    int16_t x1, y1;
    uint16_t w, h;
    gDisplay.setTextSize(size);
    gDisplay.setTextWrap(false);
    gDisplay.getTextBounds(text, 0, y, &x1, &y1, &w, &h);
    int16_t x = (gDisplay.width() - (int16_t)w) / 2;
    if (x < 0) x = 0;
    gDisplay.setTextColor(color, bg);
    gDisplay.setCursor(x, y);
    gDisplay.print(text);
}

// ----------------------------------------------------------------------------
// TEST 01 — Initialization
// ----------------------------------------------------------------------------
void runTest01Initialization() {
    Serial.println("[TEST 01] Initialization & Hardware Identification");
    printSystemInfo();
    printPinMapping();
    initDisplayController(false);

    setDisplayRotation(DEFAULT_ROTATION);
    gDisplay.fillScreen(C_DARK_BG);
    gDisplay.drawRect(4, 4, gDisplay.width() - 8, gDisplay.height() - 8, C_ACCENT);

    drawCenteredText("ESP32-S3 N16R8", 38, 2, C_ACCENT, C_DARK_BG);
    drawCenteredText("TFT DIAGNOSTIC SUITE", 66, 2, C_WHITE, C_DARK_BG);

    char buf[64];
    snprintf(buf, sizeof(buf), "Profile: %s", PROFILE_NAME);
    drawCenteredText(buf, 108, 1, C_CYAN, C_DARK_BG);

    snprintf(buf, sizeof(buf), "Driver: %s | SPI: %.1f MHz",
             getDriverName(), gDiagState.spiFrequencyHz / 1000000.0f);
    drawCenteredText(buf, 128, 1, C_WHITE, C_DARK_BG);

    snprintf(buf, sizeof(buf), "Flash: %u MB | PSRAM: %u MB",
             getDetectedFlashMB(), getDetectedPsramMB());
    drawCenteredText(buf, 148, 1, C_OK_GREEN, C_DARK_BG);

    snprintf(buf, sizeof(buf), "MISO Probe: %s", gDiagState.detectedController);
    drawCenteredText(buf, 168, 1,
                     gDiagState.misoReadConfirmed ? C_OK_GREEN : C_WARN_AMB, C_DARK_BG);

    drawCenteredText("SPI Init Sent - Verify Visual Output", 204, 1, C_MUTED, C_DARK_BG);
}

// ----------------------------------------------------------------------------
// TEST 02 — Solid Colors
// ----------------------------------------------------------------------------
void showSolidColorScreen(uint16_t color, const char* name, uint16_t textColor) {
    syncControllerFullWindow();
    uint32_t t0 = millis();
    gDisplay.fillScreen(color);
    gDiagState.lastFillTimeMs = millis() - t0;

    int16_t w = gDisplay.width();
    int16_t h = gDisplay.height();
    uint8_t titleSize = ((int16_t)strlen(name) * 18 <= w - 12) ? 3 : 2;
    int16_t cy = (h / 2) - (titleSize == 3 ? 12 : 8);
    drawCenteredText(name, cy, titleSize, textColor, color);

    char sub[40];
    snprintf(sub, sizeof(sub), "Fill: %lu ms | %.1f MHz",
             (unsigned long)gDiagState.lastFillTimeMs,
             gDiagState.spiFrequencyHz / 1000000.0f);
    drawCenteredText(sub, cy + 32, 1, textColor, color);

    char geom[32];
    snprintf(geom, sizeof(geom), "%dx%d | Rot %u (%u deg)",
             w, h, (unsigned)gDiagState.currentRotation,
             (unsigned)(gDiagState.currentRotation * 90));
    drawCenteredText(geom, h - 20, 1, textColor, color);
}

void runTest02SolidColors() {
    Serial.println("[TEST 02] Solid Colors (2s each)");
    setDisplayRotation(DEFAULT_ROTATION);

    struct ColorEntry {
        uint16_t color;
        const char* name;
        uint16_t textColor;
    };

    const ColorEntry colors[] = {
        { C_RED,     "VERMELHO / RED",    C_WHITE },
        { C_GREEN,   "VERDE / GREEN",     C_BLACK },
        { C_BLUE,    "AZUL / BLUE",       C_WHITE },
        { C_WHITE,   "BRANCO / WHITE",    C_BLACK },
        { C_BLACK,   "PRETO / BLACK",     C_WHITE },
        { C_YELLOW,  "AMARELO / YELLOW",  C_BLACK },
        { C_CYAN,    "CIANO / CYAN",      C_BLACK },
        { C_MAGENTA, "MAGENTA",           C_WHITE }
    };

    for (size_t i = 0; i < sizeof(colors) / sizeof(colors[0]); ++i) {
        Serial.printf("[TEST 02] Color %u/8: %s\n", (unsigned)(i + 1), colors[i].name);
        showSolidColorScreen(colors[i].color, colors[i].name, colors[i].textColor);
        if (responsiveDelay(SOLID_COLOR_DWELL_MS)) return;
    }
}

void showRgbQuickTest() {
    Serial.println("[TEST] Rendering RGB quick check");
    setDisplayRotation(DEFAULT_ROTATION);
    int16_t w = gDisplay.width();
    int16_t h = gDisplay.height();
    int16_t third = w / 3;

    gDisplay.fillRect(0, 0, third, h, C_RED);
    gDisplay.fillRect(third, 0, third, h, C_GREEN);
    gDisplay.fillRect(third * 2, 0, w - (third * 2), h, C_BLUE);

    gDisplay.setTextSize(3);
    gDisplay.setTextColor(C_WHITE, C_RED);
    gDisplay.setCursor(third / 2 - 9, h / 2 - 12);
    gDisplay.print("R");

    gDisplay.setTextColor(C_BLACK, C_GREEN);
    gDisplay.setCursor(third + third / 2 - 9, h / 2 - 12);
    gDisplay.print("G");

    gDisplay.setTextColor(C_WHITE, C_BLUE);
    gDisplay.setCursor(third * 2 + third / 2 - 9, h / 2 - 12);
    gDisplay.print("B");

    Serial.println("[STATUS] Verify R=Red, G=Green, B=Blue. Use 'bgr' or 'invert' if swapped.");
}

// ----------------------------------------------------------------------------
// TEST 03 — SMPTE-style Color Bars
// ----------------------------------------------------------------------------
void runTest03ColorBars() {
    Serial.println("[TEST 03] Color Bars (RGB/BGR & Inversion Verification)");
    setDisplayRotation(DEFAULT_ROTATION);

    int16_t w = gDisplay.width();
    int16_t h = gDisplay.height();
    int16_t topH = (h * 68) / 100;
    int16_t midH = (h * 12) / 100;
    int16_t botY = topH + midH;
    int16_t botH = h - botY;

    const uint16_t topBars[8] = {
        C_WHITE, C_YELLOW, C_CYAN, C_GREEN, C_MAGENTA, C_RED, C_BLUE, C_BLACK
    };
    const char* labels[8] = { "W", "Y", "C", "G", "M", "R", "B", "K" };
    const uint16_t labelFg[8] = {
        C_BLACK, C_BLACK, C_BLACK, C_BLACK, C_WHITE, C_WHITE, C_WHITE, C_WHITE
    };

    int16_t barW = w / 8;
    for (int i = 0; i < 8; ++i) {
        int16_t x = i * barW;
        int16_t bw = (i == 7) ? (w - x) : barW;
        gDisplay.fillRect(x, 0, bw, topH, topBars[i]);
        gDisplay.setTextSize(2);
        gDisplay.setTextColor(labelFg[i], topBars[i]);
        gDisplay.setCursor(x + (bw / 2) - 6, 12);
        gDisplay.print(labels[i]);
    }

    // Middle strip: pure RGB verification blocks
    int16_t third = w / 3;
    gDisplay.fillRect(0, topH, third, midH, C_RED);
    gDisplay.fillRect(third, topH, third, midH, C_GREEN);
    gDisplay.fillRect(third * 2, topH, w - third * 2, midH, C_BLUE);

    gDisplay.setTextSize(1);
    gDisplay.setTextColor(C_WHITE, C_RED);
    gDisplay.setCursor(8, topH + (midH / 2) - 4);
    gDisplay.print(third >= 96 ? "RED (0xF800)" : "RED");

    gDisplay.setTextColor(C_BLACK, C_GREEN);
    gDisplay.setCursor(third + 8, topH + (midH / 2) - 4);
    gDisplay.print(third >= 96 ? "GREEN (0x07E0)" : "GREEN");

    gDisplay.setTextColor(C_WHITE, C_BLUE);
    gDisplay.setCursor(third * 2 + 8, topH + (midH / 2) - 4);
    gDisplay.print(third >= 96 ? "BLUE (0x001F)" : "BLUE");

    // Bottom strip: grayscale ramp
    int16_t steps = 16;
    int16_t sw = w / steps;
    for (int i = 0; i < steps; ++i) {
        uint8_t v = (uint8_t)((i * 255) / (steps - 1));
        int16_t x = i * sw;
        int16_t cw = (i == steps - 1) ? (w - x) : sw;
        gDisplay.fillRect(x, botY, cw, botH, rgb565(v, v, v));
    }

    gDisplay.fillRect(4, botY + botH - 16, 210, 14, C_BLACK);
    gDisplay.setTextSize(1);
    gDisplay.setTextColor(C_WHITE, C_BLACK);
    gDisplay.setCursor(8, botY + botH - 13);
    gDisplay.printf("Order:%s Inv:%s | Check R/B swap",
                    gDiagState.bgrMode ? "BGR" : "RGB",
                    gDiagState.invertColors ? "ON" : "OFF");
}

// ----------------------------------------------------------------------------
// TEST 04 — Text & System Specs
// ----------------------------------------------------------------------------
void runTest04TextInfo() {
    Serial.println("[TEST 04] Typography & Hardware Metadata");
    setDisplayRotation(DEFAULT_ROTATION);
    gDisplay.fillScreen(C_DARK_BG);

    // Header bar
    gDisplay.fillRect(0, 0, gDisplay.width(), 34, C_CARD_BG);
    gDisplay.drawFastHLine(0, 34, gDisplay.width(), C_ACCENT);
    drawCenteredText("ESP32-S3 N16R8", 9, 2, C_ACCENT, C_CARD_BG);

    // Left-aligned specs (Size 2 + Size 1)
    gDisplay.setTextWrap(false);
    gDisplay.setTextSize(2);
    gDisplay.setTextColor(C_WHITE, C_DARK_BG);
    gDisplay.setCursor(14, 46);
    gDisplay.print("TFT SPI 2.4\"");

    gDisplay.setTextSize(1);
    gDisplay.setTextColor(C_CYAN, C_DARK_BG);
    gDisplay.setCursor(14, 72);
    gDisplay.printf("Resolucao : %d x %d px", TFT_WIDTH, TFT_HEIGHT);

    gDisplay.setTextColor(C_WHITE, C_DARK_BG);
    gDisplay.setCursor(14, 88);
    gDisplay.printf("Driver    : %s (%s)", getDriverName(), PROFILE_NAME);

    gDisplay.setCursor(14, 104);
    gDisplay.printf("Flash     : %u MB QIO @ %u MHz",
                    getDetectedFlashMB(), ESP.getFlashChipSpeed() / 1000000UL);

    gDisplay.setCursor(14, 120);
    if (getDetectedPsramMB() > 0) {
        gDisplay.setTextColor(C_OK_GREEN, C_DARK_BG);
        gDisplay.printf("PSRAM     : %u MB OPI (%u KB free)",
                        getDetectedPsramMB(), ESP.getFreePsram() / 1024UL);
    } else {
        gDisplay.setTextColor(C_WARN_AMB, C_DARK_BG);
        gDisplay.print("PSRAM     : Indisponivel (OK p/ TFT)");
    }

    gDisplay.setTextColor(C_WHITE, C_DARK_BG);
    gDisplay.setCursor(14, 136);
    gDisplay.printf("SPI Clock : %.1f MHz (MOSI=%d SCLK=%d)",
                    gDiagState.spiFrequencyHz / 1000000.0f, TFT_MOSI, TFT_SCLK);

    gDisplay.setCursor(14, 152);
    gDisplay.printf("Firmware  : v%s | CPU %u MHz", FIRMWARE_VERSION, ESP.getCpuFreqMHz());

    // Font size showcase box
    int16_t boxW = gDisplay.width() - 24;
    gDisplay.drawRoundRect(12, 172, boxW, 58, 6, C_BORDER);
    gDisplay.setTextSize(1);
    gDisplay.setTextColor(C_MUTED, C_DARK_BG);
    gDisplay.setCursor(18, 180);
    gDisplay.print(boxW >= 260 ? "Size 1: ABCDEFGHIJKLMNOPQRSTUVWXYZ 0123456789" : "Size 1: ABCDEFGHIJKLMN 0123456789");

    gDisplay.setTextSize(2);
    gDisplay.setTextColor(C_YELLOW, C_DARK_BG);
    gDisplay.setCursor(18, 194);
    gDisplay.print(boxW >= 240 ? "Size 2: 240x320 OK" : "Size 2: 240x320");

    gDisplay.setTextSize(1);
    gDisplay.setTextColor(C_ACCENT, C_DARK_BG);
    gDisplay.setCursor(gDisplay.width() - 96, 216);
    gDisplay.print("Right Align ->");
}

// ----------------------------------------------------------------------------
// TEST 05 — Geometric Shapes & Gradients
// ----------------------------------------------------------------------------
void showGradientScreen() {
    Serial.println("[TEST] Rendering RGB gradients");
    setDisplayRotation(DEFAULT_ROTATION);
    int16_t w = gDisplay.width();
    int16_t h = gDisplay.height();
    int16_t bandH = h / 4;

    for (int16_t x = 0; x < w; ++x) {
        uint8_t v = (uint8_t)((x * 255L) / (w - 1));
        gDisplay.drawFastVLine(x, 0, bandH, rgb565(v, 0, 0));
        gDisplay.drawFastVLine(x, bandH, bandH, rgb565(0, v, 0));
        gDisplay.drawFastVLine(x, bandH * 2, bandH, rgb565(0, 0, v));
        gDisplay.drawFastVLine(x, bandH * 3, h - bandH * 3, rgb565(v, v, v));
    }

    gDisplay.setTextSize(1);
    gDisplay.setTextColor(C_WHITE, C_BLACK);
    gDisplay.setCursor(6, 6);               gDisplay.print("RED GRADIENT");
    gDisplay.setCursor(6, bandH + 6);       gDisplay.print("GREEN GRADIENT");
    gDisplay.setCursor(6, bandH * 2 + 6);   gDisplay.print("BLUE GRADIENT");
    gDisplay.setCursor(6, bandH * 3 + 6);   gDisplay.print("GRAYSCALE GRADIENT");
}

void runTest05GeometricShapes() {
    Serial.println("[TEST 05] Geometric Shapes, Pixel Grid & RGB Gradients");
    setDisplayRotation(DEFAULT_ROTATION);
    gDisplay.fillScreen(C_DARK_BG);

    // Subtle pixel grid on background
    for (int16_t x = 0; x < gDisplay.width(); x += 20) {
        gDisplay.drawFastVLine(x, 0, gDisplay.height(), 0x1082);
    }
    for (int16_t y = 0; y < gDisplay.height(); y += 20) {
        gDisplay.drawFastHLine(0, y, gDisplay.width(), 0x1082);
    }

    int16_t w = gDisplay.width();
    int16_t h = gDisplay.height();

    // Header
    gDisplay.fillRect(0, 0, w, 22, C_CARD_BG);
    drawCenteredText("TEST 05: GEOMETRY & GRADIENTS", 7, 1, C_ACCENT, C_CARD_BG);

    // Responsive upper shapes row
    int16_t cellW = (w - 24) / 4;
    gDisplay.drawRect(12, 32, cellW - 6, 44, C_CYAN);
    gDisplay.fillRect(18, 38, cellW - 18, 32, C_BLUE);

    int16_t x2 = 12 + cellW;
    gDisplay.drawRoundRect(x2, 32, cellW - 6, 44, 8, C_YELLOW);
    gDisplay.fillRoundRect(x2 + 6, 38, cellW - 18, 32, 5, C_ORANGE);

    int16_t x3 = 12 + cellW * 2 + (cellW / 2) - 3;
    gDisplay.drawCircle(x3, 54, 20, C_GREEN);
    gDisplay.fillCircle(x3, 54, 12, C_OK_GREEN);

    int16_t x4 = 12 + cellW * 3 + (cellW / 2) - 3;
    gDisplay.drawTriangle(x4, 34, x4 - 20, 74, x4 + 20, 74, C_MAGENTA);
    gDisplay.fillTriangle(x4, 44, x4 - 12, 68, x4 + 12, 68, C_RED);

    // Crossed lines box & concentric circles
    int16_t boxW = (w / 2) - 16;
    gDisplay.drawRect(12, 92, boxW, 62, C_WHITE);
    for (int i = 0; i <= boxW; i += 14) {
        gDisplay.drawLine(12, 92, 12 + i, 154, C_CYAN);
        gDisplay.drawLine(12 + boxW, 154, 12 + boxW - i, 92, C_MAGENTA);
    }

    int16_t ccx = (w * 3) / 4;
    for (int r = 6; r <= 26; r += 5) {
        gDisplay.drawCircle(ccx, 123, r, rgb565(255 - r * 6, r * 8, 200));
    }

    // Compact RGB gradients near bottom
    int16_t gx = 12;
    int16_t gw = w - 24;
    int16_t gy = h - 70;
    for (int16_t i = 0; i < gw; ++i) {
        uint8_t v = (uint8_t)((i * 255L) / (gw - 1));
        gDisplay.drawFastVLine(gx + i, gy,      16, rgb565(v, 0, 0));
        gDisplay.drawFastVLine(gx + i, gy + 20, 16, rgb565(0, v, 0));
        gDisplay.drawFastVLine(gx + i, gy + 40, 16, rgb565(0, 0, v));
    }
    gDisplay.drawRect(gx, gy,      gw, 16, C_BORDER);
    gDisplay.drawRect(gx, gy + 20, gw, 16, C_BORDER);
    gDisplay.drawRect(gx, gy + 40, gw, 16, C_BORDER);
}

// ----------------------------------------------------------------------------
// TEST 06 — Rotation (0, 90, 180, 270)
// ----------------------------------------------------------------------------
void runTest06Rotation() {
    Serial.println("[TEST 06] Rotation Check (0, 90, 180, 270 deg)");
    for (uint8_t rot = 0; rot < 4; ++rot) {
        setDisplayRotation(rot);
        int16_t w = gDisplay.width();
        int16_t h = gDisplay.height();

        gDisplay.fillScreen(C_DARK_BG);
        gDisplay.drawRect(0, 0, w, h, C_ACCENT);
        gDisplay.drawRect(2, 2, w - 4, h - 4, C_CYAN);

        // Corner markers to verify boundaries
        gDisplay.fillRect(4, 4, 12, 12, C_RED);
        gDisplay.fillRect(w - 16, 4, 12, 12, C_GREEN);
        gDisplay.fillRect(4, h - 16, 12, 12, C_BLUE);
        gDisplay.fillRect(w - 16, h - 16, 12, 12, C_YELLOW);

        // Up arrow indicating top of logical screen
        int16_t cx = w / 2;
        gDisplay.fillTriangle(cx, 18, cx - 12, 36, cx + 12, 36, C_OK_GREEN);
        drawCenteredText("TOP", 40, 1, C_OK_GREEN, C_DARK_BG);

        char title[32];
        snprintf(title, sizeof(title), "ROT %u (%u deg)", rot, rot * 90);
        drawCenteredText(title, h / 2 - 18, 2, C_WHITE, C_DARK_BG);

        char res[32];
        snprintf(res, sizeof(res), "Logical: %d x %d", w, h);
        drawCenteredText(res, h / 2 + 8, 2, C_YELLOW, C_DARK_BG);

        drawCenteredText("Check corners inside frame", h - 30, 1, C_MUTED, C_DARK_BG);

        if (responsiveDelay(1800)) return;
    }
    // Restore default landscape rotation
    setDisplayRotation(DEFAULT_ROTATION);
}

// ----------------------------------------------------------------------------
// TEST 07 — Dead / Stuck Pixel Visual Inspection Patterns
// ----------------------------------------------------------------------------
void runTest07DeadPixels() {
    Serial.println("[TEST 07] Dead/Stuck Pixel Visual Inspection (requires human eye check)");
    setDisplayRotation(DEFAULT_ROTATION);
    int16_t w = gDisplay.width();
    int16_t h = gDisplay.height();

    // 1) Pure White (check dead/dark pixels & backlight uniformity)
    gDisplay.fillScreen(C_WHITE);
    gDisplay.fillRect(6, h - 20, w - 12, 16, C_BLACK);
    drawCenteredText("VISUAL CHECK: Dead Pixels / Backlight", h - 16, 1, C_WHITE, C_BLACK);
    if (responsiveDelay(1800)) return;

    // 2) Pure Black (check stuck bright pixels)
    gDisplay.fillScreen(C_BLACK);
    drawCenteredText("VISUAL CHECK: Stuck Bright Pixels", h - 16, 1, C_MUTED, C_BLACK);
    if (responsiveDelay(1800)) return;

    // 3) Checkerboard pattern (check row/column shorts)
    const int16_t cell = 16;
    for (int16_t y = 0; y < h; y += cell) {
        for (int16_t x = 0; x < w; x += cell) {
            bool light = (((x / cell) + (y / cell)) & 1) == 0;
            gDisplay.fillRect(x, y, cell, cell, light ? C_WHITE : C_BLACK);
        }
    }
    gDisplay.fillRect(24, h / 2 - 14, w - 48, 28, C_DARK_BG);
    gDisplay.drawRect(24, h / 2 - 14, w - 48, 28, C_ACCENT);
    drawCenteredText("CHECKERBOARD: Inspect Rows & Cols", h / 2 - 4, 1, C_WHITE, C_DARK_BG);
    if (responsiveDelay(2200)) return;

    // 4) Fine 1px/4px line grid (check missing lines/columns)
    gDisplay.fillScreen(C_BLACK);
    for (int16_t x = 0; x < w; x += 8) gDisplay.drawFastVLine(x, 0, h, C_CYAN);
    for (int16_t y = 0; y < h; y += 8) gDisplay.drawFastHLine(0, y, w, C_MAGENTA);
    gDisplay.fillRect(34, h / 2 - 14, w - 68, 28, C_BLACK);
    gDisplay.drawRect(34, h / 2 - 14, w - 68, 28, C_YELLOW);
    drawCenteredText("LINE GRID: Visual Inspection Only", h / 2 - 4, 1, C_YELLOW, C_BLACK);
    responsiveDelay(2000);
}

// ----------------------------------------------------------------------------
// TEST 08 — Animation & Performance Benchmark
// ----------------------------------------------------------------------------
void runTest08AnimationBenchmark() {
    Serial.println("[TEST 08] Animation & SPI Fill Benchmark");
    setDisplayRotation(DEFAULT_ROTATION);
    int16_t w = gDisplay.width();
    int16_t h = gDisplay.height();

    // Measure full-screen fill speed (average of 3 fills)
    uint32_t t0 = millis();
    gDisplay.fillScreen(C_RED);
    gDisplay.fillScreen(C_GREEN);
    gDisplay.fillScreen(C_BLUE);
    uint32_t fillAvgMs = (millis() - t0) / 3;
    if (fillAvgMs == 0) fillAvgMs = 1;
    gDiagState.lastFillTimeMs = fillAvgMs;

    gDisplay.fillScreen(C_DARK_BG);
    gDisplay.fillRect(0, 0, w, 26, C_CARD_BG);
    gDisplay.drawFastHLine(0, 26, w, C_ACCENT);
    drawCenteredText("TEST 08: ANIMATION & BENCHMARK", 9, 1, C_ACCENT, C_CARD_BG);

    // Bouncing sprites animation
    struct Ball {
        float x, y, vx, vy;
        int16_t r;
        uint16_t color;
    };
    Ball balls[4] = {
        { (float)(w * 0.25f), (float)(h * 0.32f),  4.2f,  3.1f, 12, C_RED     },
        { (float)(w * 0.50f), (float)(h * 0.48f), -3.6f,  4.0f, 10, C_GREEN   },
        { (float)(w * 0.72f), (float)(h * 0.38f),  3.1f, -3.8f, 14, C_CYAN    },
        { (float)(w * 0.60f), (float)(h * 0.62f), -4.5f, -2.7f, 11, C_YELLOW  }
    };

    const int16_t topBound = 32;
    const int16_t botBound = h - 42;
    uint32_t animStart = millis();
    uint32_t frames = 0;

    while (millis() - animStart < 4000) {
        if (processSerialCommands()) return;

        for (int i = 0; i < 4; ++i) {
            // Erase previous
            gDisplay.fillCircle((int16_t)balls[i].x, (int16_t)balls[i].y, balls[i].r, C_DARK_BG);

            // Update physics
            balls[i].x += balls[i].vx;
            balls[i].y += balls[i].vy;
            if (balls[i].x - balls[i].r <= 4 || balls[i].x + balls[i].r >= w - 4) balls[i].vx = -balls[i].vx;
            if (balls[i].y - balls[i].r <= topBound || balls[i].y + balls[i].r >= botBound) balls[i].vy = -balls[i].vy;

            // Draw new
            gDisplay.fillCircle((int16_t)balls[i].x, (int16_t)balls[i].y, balls[i].r, balls[i].color);
            gDisplay.drawCircle((int16_t)balls[i].x, (int16_t)balls[i].y, balls[i].r, C_WHITE);
        }

        frames++;
        uint32_t elapsed = millis() - animStart;
        if (elapsed > 200 && (frames % 10 == 0)) {
            gDiagState.lastFps = (frames * 1000.0f) / elapsed;
            gDisplay.fillRect(0, botBound + 4, w, h - botBound - 4, C_CARD_BG);
            gDisplay.setTextSize(1);
            gDisplay.setTextColor(C_WHITE, C_CARD_BG);
            gDisplay.setCursor(10, botBound + 12);
            gDisplay.printf("FPS: %.1f | Fill: %lu ms | SPI: %.1f MHz",
                            gDiagState.lastFps,
                            (unsigned long)gDiagState.lastFillTimeMs,
                            gDiagState.spiFrequencyHz / 1000000.0f);
            gDisplay.setTextColor(C_OK_GREEN, C_CARD_BG);
            gDisplay.setCursor(10, botBound + 26);
            gDisplay.printf("Frames: %lu | Heap: %u KB",
                            (unsigned long)frames, ESP.getFreeHeap() / 1024UL);
        }
        delay(8);
    }

    uint32_t totalElapsed = millis() - animStart;
    if (totalElapsed > 0) {
        gDiagState.lastFps = (frames * 1000.0f) / totalElapsed;
    }
    Serial.printf("[BENCH] Fill=%lu ms | AnimFPS=%.1f | SPI=%.1f MHz\n",
                  (unsigned long)gDiagState.lastFillTimeMs,
                  gDiagState.lastFps,
                  gDiagState.spiFrequencyHz / 1000000.0f);
}

// ----------------------------------------------------------------------------
// TEST 09 — Modern Dark Diagnostic Dashboard (320x240)
// ----------------------------------------------------------------------------
static void drawDashboardCard(int16_t x, int16_t y, int16_t w, int16_t h,
                              const char* label, const char* value, uint16_t accent) {
    gDisplay.fillRoundRect(x, y, w, h, 5, C_CARD_BG);
    gDisplay.drawRoundRect(x, y, w, h, 5, C_BORDER);
    gDisplay.fillRect(x + 2, y + 6, 3, h - 12, accent);

    gDisplay.setTextSize(1);
    gDisplay.setTextColor(C_MUTED, C_CARD_BG);
    gDisplay.setCursor(x + 10, y + 6);
    gDisplay.print(label);

    gDisplay.setTextSize(1);
    gDisplay.setTextColor(C_WHITE, C_CARD_BG);
    gDisplay.setCursor(x + 10, y + 20);
    gDisplay.print(value);
}

void runTest09Dashboard() {
    Serial.println("[TEST 09] Diagnostic Dashboard");
    setDisplayRotation(DEFAULT_ROTATION);
    gDisplay.fillScreen(C_DARK_BG);

    int16_t w = gDisplay.width();
    int16_t h = gDisplay.height();

    // Top bar
    gDisplay.fillRect(0, 0, w, 28, C_CARD_BG);
    gDisplay.drawFastHLine(0, 28, w, C_ACCENT);
    gDisplay.fillCircle(12, 14, 4, C_ACCENT);
    gDisplay.setTextSize(1);
    gDisplay.setTextColor(C_WHITE, C_CARD_BG);
    gDisplay.setCursor(22, 10);
    gDisplay.printf(w >= 280 ? "ESP32-S3 TFT DIAGNOSTIC v%s" : "ESP32-S3 TFT v%s", FIRMWARE_VERSION);

    gDisplay.setTextColor(C_CYAN, C_CARD_BG);
    gDisplay.setCursor(w - 54, 10);
    gDisplay.printf("%s", getDriverName());

    // Prepare runtime strings
    char bufModel[24], bufFlash[24], bufPsram[24], bufHeap[24];
    char bufCpu[24], bufSpi[24], bufUptime[24], bufFps[24];

    snprintf(bufModel, sizeof(bufModel), "%s", ESP.getChipModel());
    snprintf(bufFlash, sizeof(bufFlash), "%lu MB QIO", (unsigned long)getDetectedFlashMB());
    if (getDetectedPsramMB() > 0) {
        snprintf(bufPsram, sizeof(bufPsram), "%lu MB OPI", (unsigned long)getDetectedPsramMB());
    } else {
        snprintf(bufPsram, sizeof(bufPsram), "N/A (OK)");
    }
    snprintf(bufHeap, sizeof(bufHeap), "%lu KB free", (unsigned long)(ESP.getFreeHeap() / 1024UL));
    snprintf(bufCpu, sizeof(bufCpu), "%lu MHz Dual", (unsigned long)ESP.getCpuFreqMHz());
    snprintf(bufSpi, sizeof(bufSpi), "%.1f MHz", gDiagState.spiFrequencyHz / 1000000.0f);

    uint32_t upSec = millis() / 1000UL;
    snprintf(bufUptime, sizeof(bufUptime), "%02lu:%02lu:%02lu",
             (unsigned long)(upSec / 3600),
             (unsigned long)((upSec % 3600) / 60),
             (unsigned long)(upSec % 60));
    snprintf(bufFps, sizeof(bufFps), "%.1fFPS/%lums",
             gDiagState.lastFps, (unsigned long)gDiagState.lastFillTimeMs);

    // Responsive 2x4 Grid of metric cards (works cleanly in 240x320 portrait & 320x240 landscape)
    int16_t cardW = (w - 24) / 2;
    int16_t cardH = (h >= 300) ? 44 : 34;
    int16_t rowStep = cardH + 6;
    int16_t col2X = 16 + cardW;
    int16_t y0 = 36;

    drawDashboardCard(8,     y0,               cardW, cardH, "MCU MODEL",   bufModel,  C_ACCENT);
    drawDashboardCard(col2X, y0,               cardW, cardH, "CPU CLOCK",   bufCpu,    C_CYAN);

    drawDashboardCard(8,     y0 + rowStep,     cardW, cardH, "FLASH",       bufFlash,  C_OK_GREEN);
    drawDashboardCard(col2X, y0 + rowStep,     cardW, cardH, "PSRAM",       bufPsram,
                      getDetectedPsramMB() > 0 ? C_OK_GREEN : C_WARN_AMB);

    drawDashboardCard(8,     y0 + rowStep * 2, cardW, cardH, "FREE HEAP",   bufHeap,   C_YELLOW);
    drawDashboardCard(col2X, y0 + rowStep * 2, cardW, cardH, "SPI BUS",     bufSpi,    C_MAGENTA);

    drawDashboardCard(8,     y0 + rowStep * 3, cardW, cardH, "UPTIME",      bufUptime, C_ACCENT);
    drawDashboardCard(col2X, y0 + rowStep * 3, cardW, cardH, "PERF / FILL", bufFps,    C_ORANGE);

    // Verification status strip
    int16_t statusY = h - 48;
    gDisplay.fillRoundRect(8, statusY, w - 16, 22, 4, C_CARD_BG);
    gDisplay.drawRoundRect(8, statusY, w - 16, 22, 4, C_BORDER);
    gDisplay.setTextSize(1);
    gDisplay.setCursor(14, statusY + 7);
    gDisplay.setTextColor(C_OK_GREEN, C_CARD_BG);
    gDisplay.print("SPI:SENT ");

    gDisplay.setTextColor(gDiagState.misoReadConfirmed ? C_OK_GREEN : C_WARN_AMB, C_CARD_BG);
    gDisplay.printf("MISO:%s ", gDiagState.misoReadConfirmed ? "READ" : "N/C");

    gDisplay.setTextColor(C_CYAN, C_CARD_BG);
    gDisplay.print(w >= 280 ? "VISUAL:USER CHECK" : "VIS:CHECK");

    // Progress bar
    int16_t barY = h - 20;
    int16_t barMaxW = w - 20;
    gDisplay.drawRect(8, barY, w - 16, 12, C_BORDER);
    uint32_t dwell = DASHBOARD_DWELL_MS;
    uint32_t start = millis();
    while (millis() - start < dwell) {
        if (processSerialCommands()) return;
        uint32_t pct = ((millis() - start) * (uint32_t)barMaxW) / dwell;
        if (pct > (uint32_t)barMaxW) pct = (uint32_t)barMaxW;
        gDisplay.fillRect(10, barY + 2, (int16_t)pct, 8, C_ACCENT);
        delay(40);
    }
}

void showDriverInfoScreen() {
    setDisplayRotation(DEFAULT_ROTATION);
    gDisplay.fillScreen(C_DARK_BG);
    gDisplay.drawRect(4, 4, gDisplay.width() - 8, gDisplay.height() - 8, C_ACCENT);
    drawCenteredText(gDisplay.width() >= 280 ? "DRIVER & REGISTER PROBE" : "DRIVER PROBE", 14, 2, C_ACCENT, C_DARK_BG);

    gDisplay.setTextSize(1);
    gDisplay.setTextColor(C_WHITE, C_DARK_BG);
    gDisplay.setCursor(16, 46);
    gDisplay.printf("Active Profile : %s", PROFILE_NAME);
    gDisplay.setCursor(16, 62);
    gDisplay.printf("Active Driver  : %s", getDriverName());
    gDisplay.setCursor(16, 78);
    gDisplay.printf("SPI Frequency  : %.1f MHz", gDiagState.spiFrequencyHz / 1000000.0f);
    gDisplay.setCursor(16, 94);
    gDisplay.printf("Color Order    : %s | Invert: %s",
                    gDiagState.bgrMode ? "BGR" : "RGB",
                    gDiagState.invertColors ? "ON" : "OFF");

    gDisplay.setTextColor(C_CYAN, C_DARK_BG);
    gDisplay.setCursor(16, 118);
    gDisplay.printf("0x04 RDDID    : %02X %02X %02X %02X",
                    gDiagState.regRddid[0], gDiagState.regRddid[1],
                    gDiagState.regRddid[2], gDiagState.regRddid[3]);
    gDisplay.setCursor(16, 134);
    gDisplay.printf("0xD3 ID4      : %02X %02X %02X %02X",
                    gDiagState.regId4[0], gDiagState.regId4[1],
                    gDiagState.regId4[2], gDiagState.regId4[3]);
    gDisplay.setCursor(16, 150);
    gDisplay.printf("0x0A PWR=0x%02X  0x0B MADCTL=0x%02X",
                    gDiagState.regPowerMode, gDiagState.regMadctl);
    gDisplay.setCursor(16, 166);
    gDisplay.printf("0x0C PIX=0x%02X  0x0F DIAG=0x%02X",
                    gDiagState.regPixFmt, gDiagState.regSelfDiag);

    gDisplay.setTextColor(gDiagState.misoReadConfirmed ? C_OK_GREEN : C_WARN_AMB, C_DARK_BG);
    gDisplay.setCursor(16, 192);
    gDisplay.printf("MISO Probe: %s", gDiagState.detectedController);
    gDisplay.setTextColor(C_MUTED, C_DARK_BG);
    gDisplay.setCursor(16, 210);
    gDisplay.print("Note: 0x00/0xFF is inconclusive if MISO is N/C");
}
