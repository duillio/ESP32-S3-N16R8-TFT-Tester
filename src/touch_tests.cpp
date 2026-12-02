#include "touch_tests.h"
#include "hardware_config.h"
#include "firmware_config.h"
#include "hardware_diagnostics.h"
#include "display_tests.h"
#include "serial_commands.h"
#include <XPT2046_Touchscreen.h>
#include <Preferences.h>

static XPT2046_Touchscreen gTouch(TOUCH_CS, TOUCH_IRQ);
static TouchCalibration gTouchCal = { false, 300, 3850, 300, 3850 };
static bool gTouchInitialized = false;

static constexpr uint16_t T_BG     = 0x0841;
static constexpr uint16_t T_CARD   = 0x10A3;
static constexpr uint16_t T_BORDER = 0x2966;
static constexpr uint16_t T_ACCENT = 0x05FF;
static constexpr uint16_t T_WHITE  = 0xFFFF;
static constexpr uint16_t T_GREEN  = 0x2E8B;
static constexpr uint16_t T_YELLOW = 0xFFE0;
static constexpr uint16_t T_RED    = 0xF800;

void loadTouchCalibration() {
    Preferences prefs;
    if (prefs.begin("tft_touch", true)) {
        gTouchCal.valid = prefs.getBool("valid", false);
        gTouchCal.xMin  = prefs.getShort("xMin", 300);
        gTouchCal.xMax  = prefs.getShort("xMax", 3850);
        gTouchCal.yMin  = prefs.getShort("yMin", 300);
        gTouchCal.yMax  = prefs.getShort("yMax", 3850);
        prefs.end();
    }
    Serial.printf("[TOUCH] NVS Calibration: %s (X:%d..%d, Y:%d..%d)\n",
                  gTouchCal.valid ? "LOADED" : "DEFAULT",
                  gTouchCal.xMin, gTouchCal.xMax, gTouchCal.yMin, gTouchCal.yMax);
}

void saveTouchCalibration(const TouchCalibration& cal) {
    Preferences prefs;
    if (prefs.begin("tft_touch", false)) {
        prefs.putBool("valid", cal.valid);
        prefs.putShort("xMin", cal.xMin);
        prefs.putShort("xMax", cal.xMax);
        prefs.putShort("yMin", cal.yMin);
        prefs.putShort("yMax", cal.yMax);
        prefs.end();
        gTouchCal = cal;
        Serial.printf("[TOUCH] Calibration saved to NVS (X:%d..%d, Y:%d..%d)\n",
                      cal.xMin, cal.xMax, cal.yMin, cal.yMax);
    } else {
        Serial.println("[WARN] Failed to open NVS namespace 'tft_touch'");
    }
}

bool initTouchController() {
    deselectAllSpiChipSelects();
    pinMode(TOUCH_IRQ, INPUT_PULLUP);
    loadTouchCalibration();

    if (!gTouch.begin()) {
        Serial.println("[TOUCH] Controller init returned false (likely disconnected)");
        gDiagState.touchDetected = false;
        gTouchInitialized = false;
        return false;
    }

    gTouch.setRotation(1);
    gTouchInitialized = true;
    Serial.printf("[TOUCH] XPT2046 initialized on T_CS=GPIO%d T_IRQ=GPIO%d\n",
                  TOUCH_CS, TOUCH_IRQ);
    return true;
}

bool probeTouchPresence() {
    if (!gTouchInitialized) {
        initTouchController();
    }
    deselectAllSpiChipSelects();
    TS_Point p = gTouch.getPoint();
    // An unconnected MISO line typically returns z=0 or saturated 4095/8191
    bool plausible = (p.z > 0 && p.z < 4095 && p.x > 0 && p.x < 4095 && p.y > 0 && p.y < 4095);
    gDiagState.touchDetected = plausible;
    Serial.printf("[TOUCH] Probe raw: X=%d Y=%d Z=%d -> %s\n",
                  p.x, p.y, p.z,
                  plausible ? "ACTIVE TOUCH DETECTED" : "IDLE OR DISCONNECTED");
    return plausible;
}

static int16_t mapClamped(int16_t val, int16_t inMin, int16_t inMax, int16_t outMin, int16_t outMax) {
    if (inMax == inMin) return outMin;
    long mapped = map(val, inMin, inMax, outMin, outMax);
    if (mapped < outMin) mapped = outMin;
    if (mapped > outMax) mapped = outMax;
    return (int16_t)mapped;
}

static bool waitForTouchPoint(TS_Point& outPt, uint32_t timeoutMs) {
    uint32_t start = millis();
    while (millis() - start < timeoutMs) {
        if (processSerialCommands()) return false;
        if (gTouch.touched()) {
            TS_Point p = gTouch.getPoint();
            if (p.z > 200 && p.z < 4090 && p.x > 10 && p.x < 4090 && p.y > 10 && p.y < 4090) {
                outPt = p;
                delay(250); // debounce
                return true;
            }
        }
        delay(20);
    }
    return false;
}

void runTouchCalibration() {
    Adafruit_GFX* gfx = getDisplayGfx();
    if (!gTouchInitialized) initTouchController();

    setDisplayRotation(1);
    int16_t w = gfx->width();
    int16_t h = gfx->height();

    const int16_t targets[4][2] = {
        { 24, 24 },
        { static_cast<int16_t>(w - 24), 24 },
        { static_cast<int16_t>(w - 24), static_cast<int16_t>(h - 24) },
        { 24, static_cast<int16_t>(h - 24) }
    };
    const char* names[4] = { "TOP-LEFT", "TOP-RIGHT", "BOTTOM-RIGHT", "BOTTOM-LEFT" };
    TS_Point raw[4];

    Serial.println("[TOUCH] Starting 4-point calibration (10s timeout per point)...");
    for (int i = 0; i < 4; ++i) {
        gfx->fillScreen(T_BG);
        gfx->setTextSize(1);
        gfx->setTextColor(T_ACCENT, T_BG);
        gfx->setCursor(60, h / 2 - 12);
        gfx->printf("CALIBRATION %d/4: Touch %s", i + 1, names[i]);
        gfx->setTextColor(T_WHITE, T_BG);
        gfx->setCursor(76, h / 2 + 6);
        gfx->print("Tap the red crosshair");

        int16_t tx = targets[i][0];
        int16_t ty = targets[i][1];
        gfx->drawCircle(tx, ty, 10, T_RED);
        gfx->drawFastHLine(tx - 14, ty, 29, T_YELLOW);
        gfx->drawFastVLine(tx, ty - 14, 29, T_YELLOW);

        if (!waitForTouchPoint(raw[i], 10000)) {
            Serial.println("[TOUCH] Calibration timed out or aborted (no touch detected).");
            gfx->fillScreen(T_BG);
            gfx->setCursor(40, h / 2);
            gfx->setTextColor(T_YELLOW, T_BG);
            gfx->print("Calibration timeout - keeping previous");
            delay(1200);
            return;
        }
        Serial.printf("[TOUCH] Point %d (%s): raw X=%d Y=%d Z=%d\n",
                      i + 1, names[i], raw[i].x, raw[i].y, raw[i].z);
    }

    TouchCalibration cal;
    cal.valid = true;
    cal.xMin = min(raw[0].x, raw[3].x);
    cal.xMax = max(raw[1].x, raw[2].x);
    cal.yMin = min(raw[0].y, raw[1].y);
    cal.yMax = max(raw[2].y, raw[3].y);

    if (cal.xMax - cal.xMin > 200 && cal.yMax - cal.yMin > 200) {
        saveTouchCalibration(cal);
        gfx->fillScreen(T_BG);
        gfx->setTextColor(T_GREEN, T_BG);
        gfx->setCursor(66, h / 2 - 6);
        gfx->print("CALIBRATION SAVED TO NVS!");
        delay(1200);
    } else {
        Serial.println("[WARN] Calibration points too close; discarded.");
    }
}

static void drawTouchUiChrome(Adafruit_GFX* gfx) {
    gfx->fillScreen(T_BG);
    // Header
    gfx->fillRect(0, 0, 320, 26, T_CARD);
    gfx->drawFastHLine(0, 26, 320, T_ACCENT);
    gfx->setTextSize(1);
    gfx->setTextColor(T_ACCENT, T_CARD);
    gfx->setCursor(8, 9);
    gfx->print("XPT2046 TOUCH TEST (Draw below)");

    // Drawing canvas border
    gfx->drawRect(6, 32, 308, 162, T_BORDER);

    // Virtual buttons at bottom
    gfx->fillRoundRect(8,   202, 92, 30, 5, T_CARD);
    gfx->drawRoundRect(8,   202, 92, 30, 5, T_ACCENT);
    gfx->setTextColor(T_WHITE, T_CARD);
    gfx->setCursor(38, 213);
    gfx->print("CLEAR");

    gfx->fillRoundRect(114, 202, 92, 30, 5, T_CARD);
    gfx->drawRoundRect(114, 202, 92, 30, 5, T_YELLOW);
    gfx->setTextColor(T_YELLOW, T_CARD);
    gfx->setCursor(144, 213);
    gfx->print("CALIB");

    gfx->fillRoundRect(220, 202, 92, 30, 5, T_CARD);
    gfx->drawRoundRect(220, 202, 92, 30, 5, T_RED);
    gfx->setTextColor(T_RED, T_CARD);
    gfx->setCursor(254, 213);
    gfx->print("EXIT");
}

void runInteractiveTouchTest(uint32_t durationMs) {
    Serial.printf("[TOUCH] Entering interactive touch test (%lu ms, send any serial cmd to exit)\n",
                  (unsigned long)durationMs);
    if (!gTouchInitialized) {
        initTouchController();
    }

    Adafruit_GFX* gfx = getDisplayGfx();
    setDisplayRotation(1);
    drawTouchUiChrome(gfx);

    uint32_t start = millis();
    uint32_t touchCount = 0;

    while (millis() - start < durationMs) {
        if (processSerialCommands()) return;

        if (gTouch.touched()) {
            TS_Point p = gTouch.getPoint();
            if (p.z > 150 && p.z < 4090 && p.x > 0 && p.x < 4095 && p.y > 0 && p.y < 4095) {
                gDiagState.touchDetected = true;
                touchCount++;

                int16_t sx = mapClamped(p.x, gTouchCal.xMin, gTouchCal.xMax, 0, 319);
                int16_t sy = mapClamped(p.y, gTouchCal.yMin, gTouchCal.yMax, 0, 239);

                // Update telemetry in header
                gfx->fillRect(195, 2, 123, 22, T_CARD);
                gfx->setTextSize(1);
                gfx->setTextColor(T_GREEN, T_CARD);
                gfx->setCursor(198, 9);
                gfx->printf("X:%3d Y:%3d Z:%4d", sx, sy, p.z);

                // Virtual buttons handling
                if (sy >= 200) {
                    if (sx >= 8 && sx <= 100) {
                        Serial.println("[TOUCH] Button: CLEAR");
                        drawTouchUiChrome(gfx);
                        delay(200);
                    } else if (sx >= 114 && sx <= 206) {
                        Serial.println("[TOUCH] Button: CALIB");
                        runTouchCalibration();
                        drawTouchUiChrome(gfx);
                    } else if (sx >= 220 && sx <= 312) {
                        Serial.println("[TOUCH] Button: EXIT");
                        return;
                    }
                } else if (sy > 34 && sy < 192 && sx > 8 && sx < 312) {
                    // Draw touch point
                    gfx->fillCircle(sx, sy, 3, T_ACCENT);
                }

                if (touchCount % 5 == 1) {
                    Serial.printf("[TOUCH] Screen(%d,%d) Raw(%d,%d) Pressure=%d\n",
                                  sx, sy, p.x, p.y, p.z);
                }
            }
        }
        delay(15);
    }

    if (touchCount == 0) {
        Serial.println("[TOUCH] No touch events recorded (normal if XPT2046 is not connected).");
    }
}
