#if defined(FIRMWARE_MODE_TOF_SMILEY) && FIRMWARE_MODE_TOF_SMILEY

#include <Arduino.h>
#include <SPI.h>
#include <Wire.h>
#include <math.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ILI9341.h>
#include <VL53L0X.h>
#include <VL53L1X.h>
#include "tof_app_config.h"
#include "firmware_config.h"

// ============================================================================
// Firmware 10: ILI9341 Standard + Sensor VL53L0X/VL53L1X + Smiley Robot Face
// ============================================================================
// Preserves exact display pinout & proven Native320x240 geometry from Profile 1
// (rot 0 -> 320x240 full active area, RGB order) and I2C GPIO1/GPIO2 (0x29).

class SmileyNativeILI9341 : public Adafruit_ILI9341 {
public:
    using Adafruit_ILI9341::Adafruit_ILI9341;
    void setRotation(uint8_t m) override {
        Adafruit_ILI9341::setRotation(m);
        if ((rotation & 1) == 0) {
            _width  = 320;
            _height = 240;
        } else {
            _width  = 240;
            _height = 320;
        }
    }
};

static SmileyNativeILI9341 gTft(&SPI, TOF_TFT_DC, TOF_TFT_CS, TOF_TFT_RST);
static uint8_t gRot    = 0;     // Same orientation as working Profile 1 (320x240)
static bool    gBgr    = false; // RGB order proven on user's panel
static bool    gInvert = false;

// Vivid child-friendly color palette (RGB565) on pure black background
static constexpr uint16_t S_BLACK      = 0x0000;
static constexpr uint16_t S_WHITE      = 0xFFFF;
static constexpr uint16_t S_YELLOW     = 0xFFE0; // Bright cheerful yellow face
static constexpr uint16_t S_YELLOW_DK  = 0xFD20; // Warm golden outline / hand accent
static constexpr uint16_t S_EYE_DARK   = 0x1082; // Soft charcoal eyes/mouth
static constexpr uint16_t S_CHEEK      = 0xFBA8; // Cute rosy pink cheeks
static constexpr uint16_t S_TONGUE     = 0xF9CA; // Cute pink smile interior
static constexpr uint16_t S_MINT       = 0x4EF0; // Highlight for "OIeeee"
static constexpr uint16_t S_CYAN       = 0x3DFB; // Sparkles / antenna glow
static constexpr uint16_t S_WARN       = 0xFDE4; // Reconnecting status dot
static constexpr uint16_t S_ERR        = 0xEA28; // Sensor error status dot

// ============================================================================
// 1. Display Setup (Exact Proven Sequence from Profile 1)
// ============================================================================
static void applyMadctl() {
    uint8_t madctl = 0x00;
    switch (gRot & 0x03) {
        case 0: madctl = 0x40; break;
        case 1: madctl = 0x20; break;
        case 2: madctl = 0x80; break;
        case 3: madctl = 0xE0; break;
    }
    if (gBgr) madctl |= 0x08;
    gTft.sendCommand(0x36, &madctl, 1);
}

static void syncFullWindow() {
    uint16_t maxX = (uint16_t)(gTft.width() - 1);
    uint16_t maxY = (uint16_t)(gTft.height() - 1);
    uint8_t colData[4] = { 0x00, 0x00, (uint8_t)(maxX >> 8), (uint8_t)(maxX & 0xFF) };
    uint8_t rowData[4] = { 0x00, 0x00, (uint8_t)(maxY >> 8), (uint8_t)(maxY & 0xFF) };
    gTft.sendCommand(0x2A, colData, 4);
    gTft.sendCommand(0x2B, rowData, 4);
}

static void applySanityRegs() {
    const uint8_t pixFmt = 0x55;
    gTft.sendCommand(0x3A, &pixFmt, 1);
    const uint8_t vscrDef[6] = { 0x00, 0x00, 0x01, 0x40, 0x00, 0x00 };
    gTft.sendCommand(0x33, vscrDef, 6);
    const uint8_t vscrAdd[2] = { 0x00, 0x00 };
    gTft.sendCommand(0x37, vscrAdd, 2);
    gTft.sendCommand(0x13); // NORON
    gTft.sendCommand(0x29); // DISPON
}

static void initSmileyDisplay() {
    pinMode(TOF_TFT_CS, OUTPUT);  digitalWrite(TOF_TFT_CS, HIGH);
    pinMode(TOF_TFT_DC, OUTPUT);  digitalWrite(TOF_TFT_DC, HIGH);
    pinMode(TOF_TFT_RST, OUTPUT); digitalWrite(TOF_TFT_RST, HIGH);

    SPI.end();
    delay(10);
    SPI.begin(TOF_TFT_SCLK, TOF_TFT_MISO, TOF_TFT_MOSI, -1);

    digitalWrite(TOF_TFT_RST, HIGH);
    delay(20);
    digitalWrite(TOF_TFT_RST, LOW);
    delay(25);
    digitalWrite(TOF_TFT_RST, HIGH);
    delay(120);

    gTft.begin(TOF_TFT_SPI_HZ);
    SPI.begin(TOF_TFT_SCLK, TOF_TFT_MISO, TOF_TFT_MOSI, -1);
    applySanityRegs();
    delay(50);

    gTft.setRotation(gRot);
    gTft.invertDisplay(gInvert);
    applyMadctl();
    syncFullWindow();
    gTft.fillScreen(S_BLACK);

    Serial.printf("[TFT] Smiley display ready (%dx%d, rot=%u)\n",
                  gTft.width(), gTft.height(), (unsigned)gRot);
}

// ============================================================================
// 2. VL53L0X / VL53L1X Autodetection & Stable Presence Hysteresis
// ============================================================================
enum SmileySensorModel : uint8_t {
    SM_MODEL_NONE = 0,
    SM_MODEL_VL53L0X,
    SM_MODEL_VL53L1X,
    SM_MODEL_INCOMPATIBLE
};

static VL53L0X           gL0x;
static VL53L1X           gL1x;
static SmileySensorModel gModel       = SM_MODEL_NONE;
static bool              gSensorReady = false;
static float             gMaxRangeCm  = 200.0f;

// 5-sample median filter + hysteresis + state hold debounce
static constexpr size_t MED_N = 5;
static float    gMedBuf[MED_N]   = {0};
static size_t   gMedCount        = 0;
static size_t   gMedPos          = 0;
static float    gThreshOnCm      = TOF_PRESENCE_ON_CM;  // 60 cm
static float    gThreshOffCm     = TOF_PRESENCE_OFF_CM; // 65 cm
static bool     gSomeoneNear     = false;
static uint8_t  gConsecNear      = 0;
static uint8_t  gConsecFar       = 0;
static uint8_t  gConsecErr       = 0;
static uint32_t gLastStateFlipMs = 0;

static bool i2cRead8(uint8_t addr, uint8_t reg, uint8_t& out) {
    Wire.beginTransmission(addr);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0) return false;
    if (Wire.requestFrom((int)addr, 1) != 1) return false;
    out = Wire.read();
    return true;
}

static bool i2cRead16x2(uint8_t addr, uint16_t reg16, uint8_t& b0, uint8_t& b1) {
    Wire.beginTransmission(addr);
    Wire.write((uint8_t)(reg16 >> 8));
    Wire.write((uint8_t)(reg16 & 0xFF));
    if (Wire.endTransmission(false) != 0) return false;
    if (Wire.requestFrom((int)addr, 2) != 2) return false;
    b0 = Wire.read();
    b1 = Wire.read();
    return true;
}

static float pushMedian(float cm) {
    gMedBuf[gMedPos] = cm;
    gMedPos = (gMedPos + 1) % MED_N;
    if (gMedCount < MED_N) gMedCount++;
    float tmp[MED_N];
    for (size_t i = 0; i < gMedCount; ++i) tmp[i] = gMedBuf[i];
    for (size_t i = 1; i < gMedCount; ++i) {
        float key = tmp[i];
        int j = (int)i - 1;
        while (j >= 0 && tmp[j] > key) {
            tmp[j + 1] = tmp[j];
            j--;
        }
        tmp[j + 1] = key;
    }
    return tmp[gMedCount / 2];
}

static bool initToFAuto() {
    gSensorReady = false;
    gModel       = SM_MODEL_NONE;
    gMedCount    = 0;
    gMedPos      = 0;
    gConsecNear  = 0;
    gConsecFar   = 0;
    gConsecErr   = 0;

    Wire.end();
    delay(5);
    Wire.begin(TOF_I2C_SDA, TOF_I2C_SCL, TOF_I2C_FREQ_HZ);
    Wire.setTimeOut(40);

    Wire.beginTransmission(TOF_I2C_ADDR);
    if (Wire.endTransmission() != 0) {
        Serial.println("[TOF] Sensor not found at 0x29 (will retry every 3s)");
        return false;
    }

    // VL53L0X check: 0xC0=0xEE, 0xC1=0xAA
    uint8_t c0 = 0, c1 = 0;
    if (i2cRead8(TOF_I2C_ADDR, 0xC0, c0) && i2cRead8(TOF_I2C_ADDR, 0xC1, c1) &&
        c0 == 0xEE && c1 == 0xAA) {
        gModel      = SM_MODEL_VL53L0X;
        gMaxRangeCm = 200.0f;
        gL0x.setBus(&Wire);
        gL0x.setAddress(TOF_I2C_ADDR);
        gL0x.setTimeout(350);
        if (gL0x.init()) {
            gL0x.setMeasurementTimingBudget(50000);
            gL0x.startContinuous(100);
            gSensorReady = true;
            Serial.println("[TOF] Identified VL53L0X (max 200 cm)");
            return true;
        }
        return false;
    }

    // VL53L1X check: 0x010F..0x0110 = 0xEACC
    uint8_t mId = 0, mType = 0;
    if (i2cRead16x2(TOF_I2C_ADDR, 0x010F, mId, mType) && mId == 0xEA && mType == 0xCC) {
        gModel      = SM_MODEL_VL53L1X;
        gMaxRangeCm = 400.0f;
        gL1x.setBus(&Wire);
        gL1x.setAddress(TOF_I2C_ADDR);
        gL1x.setTimeout(350);
        if (gL1x.init()) {
            gL1x.setDistanceMode(VL53L1X::Long);
            gL1x.setMeasurementTimingBudget(50000);
            gL1x.startContinuous(100);
            gSensorReady = true;
            Serial.println("[TOF] Identified VL53L1X (max 400 cm)");
            return true;
        }
        return false;
    }

    gModel = SM_MODEL_INCOMPATIBLE;
    Serial.printf("[ERR] Incompatible I2C device at 0x29 (C0=0x%02X, 010F=0x%02X%02X)\n",
                  c0, mId, mType);
    return false;
}

// ============================================================================
// 3. Cute Animated Yellow Robot Character (Pure Primitives — Zero Flicker)
// ============================================================================
static int16_t gFaceCx = 160;
static int16_t gFaceCy = 104;
static int16_t gFaceR  = 66;

static bool     gDrawnHappy     = false;
static bool     gFaceDrawnOnce  = false;
static bool     gBlinkClosed    = false;
static int      gWavePhase      = 0;
static uint32_t gLastBlinkMs    = 0;
static uint32_t gBlinkEndMs     = 0;
static uint32_t gLastWaveMs     = 0;

static void computeLayoutGeometry() {
    int16_t w = gTft.width();
    int16_t h = gTft.height();
    gFaceCx = w / 2;
    gFaceR  = (h >= 300) ? 70 : 62;
    gFaceCy = (h >= 300) ? 136 : 104;
}

static void drawStatusDot() {
    uint16_t col = gSensorReady ? S_MINT : (gModel == SM_MODEL_INCOMPATIBLE ? S_ERR : S_WARN);
    gTft.fillCircle(gTft.width() - 12, 12, 4, col);
}

static void drawCenteredCaption(const char* text, uint16_t color, uint8_t size) {
    int16_t w = gTft.width();
    int16_t h = gTft.height();
    int16_t textY = (h >= 300) ? (gFaceCy + gFaceR + 36) : (h - 42);

    // Clear only caption strip
    gTft.fillRect(0, textY - 6, w, 38, S_BLACK);

    int16_t x1, y1;
    uint16_t tw, th;
    gTft.setTextWrap(false);
    gTft.setTextSize(size);
    gTft.getTextBounds(text, 0, 0, &x1, &y1, &tw, &th);
    gTft.setTextColor(color, S_BLACK);
    gTft.setCursor((w - (int16_t)tw) / 2, textY);
    gTft.print(text);
}

static void drawThickCurveArc(int16_t cx, int16_t cy, int16_t r,
                              float startDeg, float endDeg, int16_t thickness, uint16_t color) {
    for (float d = startDeg; d <= endDeg; d += 3.0f) {
        float rad = d * 0.0174532925f;
        int16_t px = cx + (int16_t)lroundf(cosf(rad) * r);
        int16_t py = cy + (int16_t)lroundf(sinf(rad) * r);
        gTft.fillCircle(px, py, thickness, color);
    }
}

static void drawRobotHeadBase(bool happy) {
    // Little robot antenna on top of the head
    int16_t antBaseY = gFaceCy - gFaceR;
    gTft.fillRect(gFaceCx - 3, antBaseY - 14, 6, 15, S_YELLOW_DK);
    gTft.fillCircle(gFaceCx, antBaseY - 17, 7, happy ? S_MINT : S_CYAN);
    gTft.fillCircle(gFaceCx - 2, antBaseY - 19, 2, S_WHITE);

    // Little robot ear nubs on left & right
    gTft.fillRoundRect(gFaceCx - gFaceR - 7, gFaceCy - 12, 10, 24, 4, S_YELLOW_DK);
    gTft.fillRoundRect(gFaceCx + gFaceR - 3, gFaceCy - 12, 10, 24, 4, S_YELLOW_DK);

    // Big round friendly yellow face
    gTft.fillCircle(gFaceCx, gFaceCy, gFaceR, S_YELLOW);
    gTft.drawCircle(gFaceCx, gFaceCy, gFaceR, S_YELLOW_DK);
    gTft.drawCircle(gFaceCx, gFaceCy, gFaceR - 1, S_YELLOW_DK);

    // Rosy cheeks when happy
    if (happy) {
        gTft.fillCircle(gFaceCx - 34, gFaceCy + 10, 9, S_CHEEK);
        gTft.fillCircle(gFaceCx + 34, gFaceCy + 10, 9, S_CHEEK);
    }
}

static void drawEyes(bool happy, bool closed) {
    int16_t exOff = 23;
    int16_t ey    = gFaceCy - 14;

    // Clear only the two eye regions with face yellow
    gTft.fillCircle(gFaceCx - exOff, ey, 14, S_YELLOW);
    gTft.fillCircle(gFaceCx + exOff, ey, 14, S_YELLOW);

    if (closed) {
        // Cute soft closed blink lines
        gTft.fillRoundRect(gFaceCx - exOff - 10, ey - 1, 20, 4, 2, S_EYE_DARK);
        gTft.fillRoundRect(gFaceCx + exOff - 10, ey - 1, 20, 4, 2, S_EYE_DARK);
        return;
    }

    if (happy) {
        // Expressive joyful smiling eyes (curved upward arches ^ ^)
        drawThickCurveArc(gFaceCx - exOff, ey + 6, 11, 205.0f, 335.0f, 2, S_EYE_DARK);
        drawThickCurveArc(gFaceCx + exOff, ey + 6, 11, 205.0f, 335.0f, 2, S_EYE_DARK);
    } else {
        // Friendly, slightly serious round eyes with white sparkle dots
        gTft.fillCircle(gFaceCx - exOff, ey, 9, S_EYE_DARK);
        gTft.fillCircle(gFaceCx + exOff, ey, 9, S_EYE_DARK);
        gTft.fillCircle(gFaceCx - exOff - 3, ey - 3, 3, S_WHITE);
        gTft.fillCircle(gFaceCx + exOff - 3, ey - 3, 3, S_WHITE);
        // Gentle thoughtful eyebrows
        gTft.fillRoundRect(gFaceCx - exOff - 10, ey - 15, 20, 3, 1, S_YELLOW_DK);
        gTft.fillRoundRect(gFaceCx + exOff - 10, ey - 15, 20, 3, 1, S_YELLOW_DK);
    }
}

static void drawMouth(bool happy) {
    int16_t my = gFaceCy + 18;
    // Clear mouth zone
    gTft.fillRoundRect(gFaceCx - 30, my - 10, 60, 36, 8, S_YELLOW);

    if (happy) {
        // Big cheerful open smile
        drawThickCurveArc(gFaceCx, my - 6, 22, 22.0f, 158.0f, 3, S_EYE_DARK);
        // Cute rosy smile highlight inside
        drawThickCurveArc(gFaceCx, my - 4, 15, 38.0f, 142.0f, 2, S_TONGUE);
    } else {
        // Cute calm serious-friendly straight mouth
        gTft.fillRoundRect(gFaceCx - 16, my + 2, 32, 5, 2, S_EYE_DARK);
    }
}

static void drawSparkle(int16_t x, int16_t y, int16_t r, uint16_t color) {
    gTft.drawFastHLine(x - r, y, r * 2 + 1, color);
    gTft.drawFastVLine(x, y - r, r * 2 + 1, color);
}

static void drawWavingHand(int phase, bool visible) {
    // Positioned cleanly to the right of the robot face inside active screen bounds
    int16_t baseX = gFaceCx + gFaceR + 22;
    int16_t baseY = gFaceCy + 20;
    if (baseX + 24 >= gTft.width()) {
        baseX = gTft.width() - 26;
    }

    // Erase only the small hand animation box
    gTft.fillRect(baseX - 24, baseY - 46, 48, 56, S_BLACK);
    if (!visible) return;

    // Gentle wave angle oscillating left/center/right
    static const float anglesDeg[4] = { -115.0f, -90.0f, -65.0f, -90.0f };
    float rad = anglesDeg[phase & 3] * 0.0174532925f;
    int16_t handX = baseX + (int16_t)lroundf(cosf(rad) * 24.0f);
    int16_t handY = baseY + (int16_t)lroundf(sinf(rad) * 24.0f);

    // Cute robot arm + waving mitten hand
    gTft.drawLine(baseX, baseY, handX, handY, S_YELLOW_DK);
    gTft.drawLine(baseX + 1, baseY, handX + 1, handY, S_YELLOW_DK);
    gTft.drawLine(baseX - 1, baseY, handX - 1, handY, S_YELLOW_DK);
    gTft.fillCircle(handX, handY, 10, S_YELLOW);
    gTft.drawCircle(handX, handY, 10, S_YELLOW_DK);

    // Little sparkle above the waving hand
    uint16_t spCol = (phase & 1) ? S_CYAN : S_MINT;
    drawSparkle(handX + ((phase & 1) ? 8 : -8), handY - 14, 4, spCol);
}

static void renderFullCharacter(bool happy, bool forceFullClear) {
    if (forceFullClear) {
        gTft.fillScreen(S_BLACK);
    }
    drawRobotHeadBase(happy);
    drawEyes(happy, false);
    drawMouth(happy);
    drawWavingHand(gWavePhase, happy);

    // Cute sparkle on left side when happy (clear when alone)
    int16_t leftSpX = gFaceCx - gFaceR - 22;
    int16_t leftSpY = gFaceCy - 24;
    if (leftSpX > 10) {
        gTft.fillRect(leftSpX - 8, leftSpY - 8, 17, 17, S_BLACK);
        if (happy) drawSparkle(leftSpX, leftSpY, 6, S_CYAN);
    }

    if (happy) {
        drawCenteredCaption("OIeeee", S_MINT, 3);
    } else {
        drawCenteredCaption("Estou sozinho", S_WHITE, (gTft.width() >= 280) ? 3 : 2);
    }
    drawStatusDot();
    gDrawnHappy    = happy;
    gFaceDrawnOnce = true;
}

// ============================================================================
// 4. Non-Blocking Loop, Sensor Polling & Serial CLI
// ============================================================================
static uint32_t gLastMeasureMs   = 0;
static uint32_t gLastReconnectMs = 0;
static uint32_t gLastLogMs       = 0;
static String   gCmdBuf;

static void updatePresenceFromSensor() {
    bool valid      = false;
    bool outOfRange = false;
    bool commErr    = false;
    uint16_t rawMm  = 0;
    float filtCm    = 0.0f;

    if (gModel == SM_MODEL_VL53L0X) {
        rawMm = gL0x.readRangeContinuousMillimeters();
        if (gL0x.timeoutOccurred() || rawMm == 65535) {
            commErr = true;
        } else if (rawMm >= 8190 || rawMm > 2100) {
            outOfRange = true;
            filtCm     = gMaxRangeCm;
        } else {
            valid  = true;
            filtCm = pushMedian(rawMm / 10.0f);
        }
    } else if (gModel == SM_MODEL_VL53L1X) {
        rawMm = gL1x.read(true);
        if (gL1x.timeoutOccurred()) {
            commErr = true;
        } else {
            VL53L1X::RangeStatus st = gL1x.ranging_data.range_status;
            if (st == VL53L1X::RangeValid || st == VL53L1X::RangeValidMinRangeClipped) {
                valid  = true;
                filtCm = pushMedian(rawMm / 10.0f);
            } else if (st == VL53L1X::SignalFail || st == VL53L1X::OutOfBoundsFail ||
                       st == VL53L1X::WrapTargetFail) {
                outOfRange = true;
                filtCm     = gMaxRangeCm;
            }
        }
    } else {
        commErr = true;
    }

    if (commErr) {
        gConsecErr++;
        if (gConsecErr >= 3) {
            gSensorReady = false;
            gLastReconnectMs = millis();
            drawStatusDot();
            Serial.println("[WARN] ToF communication lost — retrying every 3s");
        }
        return;
    }
    gConsecErr = 0;

    if (!valid && !outOfRange) {
        return; // Invalid reading never flips state
    }

    uint32_t now = millis();
    if (outOfRange || filtCm > gThreshOffCm) {
        gConsecFar++;
        gConsecNear = 0;
        if (gSomeoneNear && gConsecFar >= 3 && (now - gLastStateFlipMs >= 600)) {
            gSomeoneNear     = false;
            gLastStateFlipMs = now;
            Serial.println("[SMILEY] State -> ALONE ('Estou sozinho')");
        }
    } else if (filtCm <= gThreshOnCm) {
        gConsecNear++;
        gConsecFar = 0;
        if (!gSomeoneNear && gConsecNear >= 2 && (now - gLastStateFlipMs >= 400)) {
            gSomeoneNear     = true;
            gLastStateFlipMs = now;
            Serial.printf("[SMILEY] State -> HAPPY ('OIeeee' @ %.1f cm)\n", filtCm);
        }
    } else {
        // Hysteresis band (60..65 cm): keep current state
        gConsecNear = 0;
        gConsecFar  = 0;
    }

    if (now - gLastLogMs >= 1500) {
        gLastLogMs = now;
        if (valid) {
            Serial.printf("[DISTANCE] %.1f cm | State=%s\n",
                          filtCm, gSomeoneNear ? "HAPPY (OIeeee)" : "ALONE (Estou sozinho)");
        } else {
            Serial.printf("[DISTANCE] OUT_OF_RANGE | State=%s\n",
                          gSomeoneNear ? "HAPPY" : "ALONE");
        }
    }
}

static void handleSmileyCmd(String cmd) {
    cmd.trim();
    cmd.toLowerCase();
    if (cmd.length() == 0) return;

    Serial.printf("[CMD] > %s\n", cmd.c_str());
    if (cmd == "help" || cmd == "?") {
        Serial.println("Commands: help | info | rot 0|1|2|3 | bgr | invert | threshold <cm>");
    } else if (cmd == "info") {
        Serial.printf("[INFO] %s | TFT=%dx%d Rot=%u | Ready=%d | State=%s | Thresh=%.0f/%.0f cm\n",
                      ESP.getChipModel(), gTft.width(), gTft.height(), (unsigned)gRot,
                      gSensorReady ? 1 : 0, gSomeoneNear ? "HAPPY" : "ALONE",
                      gThreshOnCm, gThreshOffCm);
    } else if (cmd == "rot 0" || cmd == "rot 1" || cmd == "rot 2" || cmd == "rot 3") {
        gRot = (uint8_t)(cmd.charAt(4) - '0');
        gTft.setRotation(gRot);
        applyMadctl();
        syncFullWindow();
        computeLayoutGeometry();
        renderFullCharacter(gSomeoneNear, true);
    } else if (cmd == "bgr") {
        gBgr = !gBgr;
        applyMadctl();
    } else if (cmd == "invert") {
        gInvert = !gInvert;
        gTft.invertDisplay(gInvert);
    } else if (cmd.startsWith("threshold ")) {
        float v = cmd.substring(10).toFloat();
        if (v >= 10.0f && v <= 350.0f) {
            gThreshOnCm  = v;
            gThreshOffCm = v + 5.0f;
            Serial.printf("[TOF] Threshold=%.0f/%.0f cm\n", gThreshOnCm, gThreshOffCm);
        }
    }
}

void tofSmileySetup() {
    Serial.begin(115200);
    uint32_t t0 = millis();
    while (!Serial && (millis() - t0 < 1200)) delay(10);

    Serial.println();
    Serial.println("============================================================");
    Serial.printf("[BOOT] Firmware 10 — Smiley Robot + VL53L0X/VL53L1X v%s\n", FIRMWARE_VERSION);
    Serial.println("============================================================");

    // Stage 1: Initialize display & draw character IMMEDIATELY before I2C
    initSmileyDisplay();
    computeLayoutGeometry();
    gSomeoneNear = false;
    renderFullCharacter(false, true);

    // Stage 2: Initialize I2C & autodetect VL53L0X / VL53L1X
    initToFAuto();
    drawStatusDot();

    uint32_t now = millis();
    gLastMeasureMs   = now;
    gLastReconnectMs = now;
    gLastBlinkMs     = now;
    gLastWaveMs      = now;
}

void tofSmileyLoop() {
    while (Serial.available() > 0) {
        char c = (char)Serial.read();
        if (c == '\r') continue;
        if (c == '\n') {
            handleSmileyCmd(gCmdBuf);
            gCmdBuf = "";
        } else if (gCmdBuf.length() < 64) {
            gCmdBuf += c;
        }
    }

    uint32_t now = millis();

    // Sensor polling or automatic 3s reconnect
    if (!gSensorReady) {
        if (now - gLastReconnectMs >= TOF_RECONNECT_INTERVAL_MS) {
            gLastReconnectMs = now;
            if (initToFAuto()) {
                drawStatusDot();
            }
        }
    } else if (now - gLastMeasureMs >= TOF_MEASURE_INTERVAL_MS) {
        gLastMeasureMs = now;
        updatePresenceFromSensor();
    }

    // Smooth state transition (no full-screen black flash!)
    if (!gFaceDrawnOnce || gSomeoneNear != gDrawnHappy) {
        renderFullCharacter(gSomeoneNear, false);
        gBlinkClosed = false;
        gLastBlinkMs = now;
        gLastWaveMs  = now;
    }

    // Gentle eye blink every ~3.4 seconds (140 ms closed)
    if (!gBlinkClosed && (now - gLastBlinkMs >= 3400)) {
        gBlinkClosed = true;
        gBlinkEndMs  = now + 140;
        drawEyes(gDrawnHappy, true);
    } else if (gBlinkClosed && now >= gBlinkEndMs) {
        gBlinkClosed = false;
        gLastBlinkMs = now;
        drawEyes(gDrawnHappy, false);
    }

    // Gentle waving hand animation when happy (~320 ms per step)
    if (gDrawnHappy && (now - gLastWaveMs >= 320)) {
        gLastWaveMs = now;
        gWavePhase  = (gWavePhase + 1) & 3;
        drawWavingHand(gWavePhase, true);
    }

    delay(10);
}

#endif // FIRMWARE_MODE_TOF_SMILEY
