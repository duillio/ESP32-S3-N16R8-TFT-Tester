#if defined(FIRMWARE_MODE_TOF) && FIRMWARE_MODE_TOF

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
// 1. Display Driver — Exact Proven Geometry & Init from Profile 1 (Standard)
// ============================================================================
// No GFXcanvas16 / no PSRAM dependency / direct drawing for maximum stability.
class TofNativeILI9341 : public Adafruit_ILI9341 {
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

static TofNativeILI9341 gTft(&SPI, TOF_TFT_DC, TOF_TFT_CS, TOF_TFT_RST);
static uint8_t gRot    = TOF_TFT_ROTATION;
static bool    gBgr    = (TOF_TFT_BGR != 0);
static bool    gInvert = (TOF_TFT_INVERT != 0);

static void applyDisplayMadctl() {
    uint8_t madctl = 0x00;
    switch (gRot & 0x03) {
        case 0: madctl = 0x40; break; // 320x240 Landscape
        case 1: madctl = 0x20; break; // 240x320 Portrait (default for Firmware 9)
        case 2: madctl = 0x80; break; // 320x240 Landscape 180
        case 3: madctl = 0xE0; break; // 240x320 Portrait 180
    }
    if (gBgr) madctl |= 0x08;
    gTft.sendCommand(0x36, &madctl, 1);
}

static void syncDisplayFullWindow() {
    uint16_t maxX = (uint16_t)(gTft.width() - 1);
    uint16_t maxY = (uint16_t)(gTft.height() - 1);
    uint8_t colData[4] = { 0x00, 0x00, (uint8_t)(maxX >> 8), (uint8_t)(maxX & 0xFF) };
    uint8_t rowData[4] = { 0x00, 0x00, (uint8_t)(maxY >> 8), (uint8_t)(maxY & 0xFF) };
    gTft.sendCommand(0x2A, colData, 4);
    gTft.sendCommand(0x2B, rowData, 4);
}

static void applyIli9341SanityRegs() {
    const uint8_t pixFmt = 0x55;
    gTft.sendCommand(0x3A, &pixFmt, 1);
    const uint8_t vscrDef[6] = { 0x00, 0x00, 0x01, 0x40, 0x00, 0x00 };
    gTft.sendCommand(0x33, vscrDef, 6);
    const uint8_t vscrAdd[2] = { 0x00, 0x00 };
    gTft.sendCommand(0x37, vscrAdd, 2);
    gTft.sendCommand(0x13); // NORON
    gTft.sendCommand(0x29); // DISPON
}

static void initDisplayStage1() {
    Serial.printf("[SPI] MOSI=%d\n", TOF_TFT_MOSI);
    Serial.printf("[SPI] SCK=%d\n", TOF_TFT_SCLK);
    Serial.printf("[SPI] MISO=%d\n", TOF_TFT_MISO);
    Serial.printf("[TFT] CS=%d\n", TOF_TFT_CS);
    Serial.printf("[TFT] DC=%d\n", TOF_TFT_DC);
    Serial.printf("[TFT] RESET=%d\n", TOF_TFT_RST);
    Serial.println("[TFT] Initializing display");

    // Configure ONLY TFT control pins (no touch/SD/camera init)
    pinMode(TOF_TFT_CS, OUTPUT);  digitalWrite(TOF_TFT_CS, HIGH);
    pinMode(TOF_TFT_DC, OUTPUT);  digitalWrite(TOF_TFT_DC, HIGH);
    pinMode(TOF_TFT_RST, OUTPUT); digitalWrite(TOF_TFT_RST, HIGH);

    // Exact SPI init from working Profile 1
    SPI.end();
    delay(10);
    SPI.begin(TOF_TFT_SCLK, TOF_TFT_MISO, TOF_TFT_MOSI, -1);

    // Exact hardware reset timing from working Profile 1
    digitalWrite(TOF_TFT_RST, HIGH);
    delay(20);
    digitalWrite(TOF_TFT_RST, LOW);
    delay(25);
    digitalWrite(TOF_TFT_RST, HIGH);
    delay(120);

    // Exact ILI9341 init + SPI re-bind + sanity regs + post-init delay
    gTft.begin(TOF_TFT_SPI_HZ);
    SPI.begin(TOF_TFT_SCLK, TOF_TFT_MISO, TOF_TFT_MOSI, -1);
    applyIli9341SanityRegs();
    delay(50);

    // Clear full GRAM in rot 0 (320x240) first, matching Profile 1
    gRot = 0;
    gTft.setRotation(0);
    applyDisplayMadctl();
    syncDisplayFullWindow();
    gTft.fillScreen(TOF_COL_BG);

    // Switch to Portrait 240x320 (rot 1)
    gRot = TOF_TFT_ROTATION;
    gTft.setRotation(gRot);
    gTft.invertDisplay(gInvert);
    applyDisplayMadctl();
    syncDisplayFullWindow();
    gTft.fillScreen(TOF_COL_BG);

    Serial.println("[TFT] Initialization completed");
    Serial.printf("[TFT] Width=%d\n", gTft.width());
    Serial.printf("[TFT] Height=%d\n", gTft.height());
}

// ============================================================================
// 2. Sensor Abstraction & ST Official Register Autodetection (VL53L0X/VL53L1X)
// ============================================================================
enum SensorModel : uint8_t {
    MODEL_NONE = 0,
    MODEL_VL53L0X,
    MODEL_VL53L1X,
    MODEL_INCOMPATIBLE
};

enum PresenceState : uint8_t {
    STATE_SEARCHING = 0,
    STATE_WAITING,
    STATE_NONE,
    STATE_DETECTED,
    STATE_ERROR
};

static VL53L0X     gL0x;
static VL53L1X     gL1x;
static SensorModel gModel          = MODEL_NONE;
static bool        gSensorReady    = false;
static float       gMaxRangeCm     = 200.0f;
static char        gModelLabel[18] = "BUSCANDO...";
static char        gErrorMsg[48]   = "";
static uint8_t     gRegC0          = 0;
static uint8_t     gRegC1          = 0;
static uint16_t    gReg010F        = 0;

// Median filter (5 samples) & presence hysteresis
static constexpr size_t MED_N = 5;
static float         gMedBuf[MED_N]   = {0};
static size_t        gMedCount        = 0;
static size_t        gMedPos          = 0;
static float         gThreshOnCm      = TOF_PRESENCE_ON_CM;
static float         gThreshOffCm     = TOF_PRESENCE_OFF_CM;
static PresenceState gPresence        = STATE_SEARCHING;
static uint8_t       gConsecNear      = 0;
static uint8_t       gConsecFar       = 0;
static uint8_t       gConsecErr       = 0;
static bool          gHasEverRead     = false;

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

static void resetMeasurementState() {
    gMedCount   = 0;
    gMedPos     = 0;
    gConsecNear = 0;
    gConsecFar  = 0;
    gConsecErr  = 0;
    gHasEverRead = false;
}

static bool initI2cAndDetectSensor() {
    gSensorReady = false;
    gModel       = MODEL_NONE;
    gRegC0       = 0;
    gRegC1       = 0;
    gReg010F     = 0;

    Serial.printf("[I2C] SDA=%d\n", TOF_I2C_SDA);
    Serial.printf("[I2C] SCL=%d\n", TOF_I2C_SCL);
    Serial.printf("[I2C] Frequency=%lu\n", (unsigned long)TOF_I2C_FREQ_HZ);

    Wire.end();
    delay(5);
    Wire.begin(TOF_I2C_SDA, TOF_I2C_SCL, TOF_I2C_FREQ_HZ);
    Wire.setTimeOut(40);

    Serial.println("[I2C] Scanning devices");
    bool found0x29 = false;
    for (uint8_t addr = 0x08; addr <= 0x77; ++addr) {
        Wire.beginTransmission(addr);
        if (Wire.endTransmission() == 0) {
            Serial.printf("[I2C] Found 0x%02X\n", addr);
            if (addr == TOF_I2C_ADDR) found0x29 = true;
        }
    }

    if (!found0x29) {
        snprintf(gModelLabel, sizeof(gModelLabel), "SEM SENSOR");
        snprintf(gErrorMsg, sizeof(gErrorMsg), "Sem resposta em 0x29");
        gPresence = STATE_ERROR;
        Serial.println("[TOF] No device found at 0x29");
        return false;
    }

    Serial.println("[TOF] Device found at 0x29");
    Serial.println("[TOF] Reading identification registers");

    // Probe 1: VL53L0X (8-bit registers 0xC0=0xEE, 0xC1=0xAA)
    uint8_t rC0 = 0, rC1 = 0;
    bool ok0 = i2cRead8(TOF_I2C_ADDR, 0xC0, rC0) && i2cRead8(TOF_I2C_ADDR, 0xC1, rC1);
    gRegC0 = rC0;
    gRegC1 = rC1;
    if (ok0 && rC0 == 0xEE && rC1 == 0xAA) {
        gModel      = MODEL_VL53L0X;
        gMaxRangeCm = 200.0f;
        snprintf(gModelLabel, sizeof(gModelLabel), "VL53L0X");
        Serial.println("[TOF] Sensor identified: VL53L0X (0xC0=0xEE, 0xC1=0xAA)");

        gL0x.setBus(&Wire);
        gL0x.setAddress(TOF_I2C_ADDR);
        gL0x.setTimeout(350);
        if (!gL0x.init()) {
            snprintf(gErrorMsg, sizeof(gErrorMsg), "Falha init VL53L0X");
            gPresence = STATE_ERROR;
            Serial.println("[ERR] VL53L0X init() failed");
            return false;
        }
        gL0x.setMeasurementTimingBudget(50000);
        gL0x.startContinuous(100);
        resetMeasurementState();
        gSensorReady = true;
        gPresence    = STATE_WAITING;
        snprintf(gErrorMsg, sizeof(gErrorMsg), "Aguardando leitura...");
        Serial.println("[TOF] Driver initialized (VL53L0X, max 200 cm)");
        return true;
    }

    // Probe 2: VL53L1X (16-bit register 0x010F..0x0110 = 0xEACC)
    uint8_t mId = 0, mType = 0;
    bool ok1 = i2cRead16x2(TOF_I2C_ADDR, 0x010F, mId, mType);
    gReg010F = ((uint16_t)mId << 8) | mType;
    if (ok1 && mId == 0xEA && mType == 0xCC) {
        gModel      = MODEL_VL53L1X;
        gMaxRangeCm = 400.0f;
        snprintf(gModelLabel, sizeof(gModelLabel), "VL53L1X");
        Serial.println("[TOF] Sensor identified: VL53L1X (0x010F=0xEACC)");

        gL1x.setBus(&Wire);
        gL1x.setAddress(TOF_I2C_ADDR);
        gL1x.setTimeout(350);
        if (!gL1x.init()) {
            snprintf(gErrorMsg, sizeof(gErrorMsg), "Falha init VL53L1X");
            gPresence = STATE_ERROR;
            Serial.println("[ERR] VL53L1X init() failed");
            return false;
        }
        gL1x.setDistanceMode(VL53L1X::Long);
        gL1x.setMeasurementTimingBudget(50000);
        gL1x.startContinuous(100);
        resetMeasurementState();
        gSensorReady = true;
        gPresence    = STATE_WAITING;
        snprintf(gErrorMsg, sizeof(gErrorMsg), "Aguardando leitura...");
        Serial.println("[TOF] Driver initialized (VL53L1X, max 400 cm)");
        return true;
    }

    gModel = MODEL_INCOMPATIBLE;
    snprintf(gModelLabel, sizeof(gModelLabel), "INCOMPATIVEL");
    snprintf(gErrorMsg, sizeof(gErrorMsg), "ID invalido (%02X/%04X)", rC0, (unsigned)gReg010F);
    gPresence = STATE_ERROR;
    Serial.printf("[ERR] Incompatible I2C device at 0x29 (C0=0x%02X, 010F=0x%04X)\n",
                  rC0, (unsigned)gReg010F);
    return false;
}

// ============================================================================
// 3. Direct-Draw 240x320 Portrait Dashboard (Zero Sprite / Zero Flicker)
// ============================================================================
static constexpr int16_t GAUGE_CX = 120;
static constexpr int16_t GAUGE_CY = 142;
static constexpr int16_t GAUGE_R_OUT = 78;
static constexpr int16_t GAUGE_R_IN  = 64;
static constexpr int     GAUGE_SEGS  = 36; // 5 degrees per segment

static int           gDrawnSegments   = -1;
static uint16_t      gDrawnArcColor   = 0;
static char          gDrawnValStr[16] = "";
static char          gDrawnMaxStr[16] = "";
static char          gDrawnModel[18]  = "";
static PresenceState gDrawnHeadState  = (PresenceState)255;
static PresenceState gDrawnPresState  = (PresenceState)255;
static char          gDrawnPresSub[48]= "";

static void drawGaugeSegment(int segIndex, uint16_t color) {
    // segIndex 0 (left, 180 deg) .. GAUGE_SEGS-1 (right, 0 deg)
    float degStart = 180.0f - (segIndex * (180.0f / GAUGE_SEGS));
    float degEnd   = 180.0f - ((segIndex + 1) * (180.0f / GAUGE_SEGS));
    for (float d = degStart; d > degEnd; d -= 1.25f) {
        float rad = d * 0.0174532925f;
        float c = cosf(rad);
        float s = sinf(rad);
        int16_t x0 = GAUGE_CX + (int16_t)lroundf(c * GAUGE_R_IN);
        int16_t y0 = GAUGE_CY - (int16_t)lroundf(s * GAUGE_R_IN);
        int16_t x1 = GAUGE_CX + (int16_t)lroundf(c * GAUGE_R_OUT);
        int16_t y1 = GAUGE_CY - (int16_t)lroundf(s * GAUGE_R_OUT);
        gTft.drawLine(x0, y0, x1, y1, color);
    }
}

static void drawStaticInfoCard(int16_t x, int16_t y, int16_t w, int16_t h,
                               const char* label, const char* value, uint16_t accent) {
    gTft.fillRoundRect(x, y, w, h, 8, TOF_COL_CARD);
    gTft.drawRoundRect(x, y, w, h, 8, TOF_COL_INACTIVE);
    gTft.fillRect(x + 2, y + 7, 3, h - 14, accent);

    gTft.setTextWrap(false);
    gTft.setTextSize(1);
    gTft.setTextColor(TOF_COL_SUBTEXT, TOF_COL_CARD);
    gTft.setCursor(x + 10, y + 6);
    gTft.print(label);

    gTft.setTextSize(2);
    gTft.setTextColor(TOF_COL_TEXT, TOF_COL_CARD);
    gTft.setCursor(x + 10, y + 17);
    gTft.print(value);
}

static void updateHeaderUI() {
    if (gDrawnHeadState == gPresence && strncmp(gDrawnModel, gModelLabel, sizeof(gDrawnModel)) == 0) {
        return;
    }
    gDrawnHeadState = gPresence;
    snprintf(gDrawnModel, sizeof(gDrawnModel), "%s", gModelLabel);

    uint16_t dotCol = TOF_COL_ACTIVE;
    if (gPresence == STATE_ERROR) {
        dotCol = TOF_COL_ERROR;
    } else if (gPresence == STATE_SEARCHING || gPresence == STATE_WAITING) {
        dotCol = TOF_COL_WARN;
    }

    gTft.fillRoundRect(8, 6, 224, 34, 8, TOF_COL_CARD);
    gTft.drawRoundRect(8, 6, 224, 34, 8, TOF_COL_INACTIVE);
    gTft.fillCircle(20, 23, 5, dotCol);

    gTft.setTextWrap(false);
    gTft.setTextSize(1);
    gTft.setTextColor(TOF_COL_TEXT, TOF_COL_CARD);
    gTft.setCursor(32, 12);
    gTft.print("ToF DISTANCE SENSOR");

    gTft.setTextColor(TOF_COL_SUBTEXT, TOF_COL_CARD);
    gTft.setCursor(32, 26);
    gTft.print("SENSOR: ");
    gTft.setTextColor(dotCol, TOF_COL_CARD);
    gTft.print(gModelLabel);
}

static void updatePresenceUI(const char* subLine) {
    const char* safeSub = subLine ? subLine : "";
    if (gDrawnPresState == gPresence && strncmp(gDrawnPresSub, safeSub, sizeof(gDrawnPresSub)) == 0) {
        return;
    }
    gDrawnPresState = gPresence;
    snprintf(gDrawnPresSub, sizeof(gDrawnPresSub), "%s", safeSub);

    uint16_t bgCol  = TOF_COL_CARD;
    uint16_t fgCol  = TOF_COL_WARN;
    uint16_t brdCol = TOF_COL_WARN;
    const char* title = "BUSCANDO SENSOR";

    switch (gPresence) {
        case STATE_DETECTED:
            bgCol  = TOF_COL_PRESENT_BG;
            fgCol  = TOF_COL_ACTIVE;
            brdCol = TOF_COL_ACTIVE;
            title  = "PRESENCA DETECTADA";
            break;
        case STATE_NONE:
            bgCol  = TOF_COL_CLEAR_BG;
            fgCol  = TOF_COL_CLEAR_ACC;
            brdCol = TOF_COL_CLEAR_ACC;
            title  = "SEM PRESENCA";
            break;
        case STATE_ERROR:
            bgCol  = TOF_COL_ERROR_BG;
            fgCol  = TOF_COL_ERROR;
            brdCol = TOF_COL_ERROR;
            title  = "ERRO NO SENSOR";
            break;
        case STATE_WAITING:
            bgCol  = TOF_COL_CARD;
            fgCol  = TOF_COL_WARN;
            brdCol = TOF_COL_WARN;
            title  = "AGUARDANDO LEITURA";
            break;
        default:
            break;
    }

    const int16_t x = 8, y = 175, w = 224, h = 42;
    gTft.fillRoundRect(x, y, w, h, 8, bgCol);
    gTft.drawRoundRect(x, y, w, h, 8, brdCol);

    int16_t x1, y1;
    uint16_t tw, th;
    uint8_t sz = ((int16_t)strlen(title) * 12 <= w - 12) ? 2 : 1;
    gTft.setTextWrap(false);
    gTft.setTextSize(sz);
    gTft.getTextBounds(title, 0, 0, &x1, &y1, &tw, &th);
    gTft.setTextColor(fgCol, bgCol);
    gTft.setCursor(x + (w - (int16_t)tw) / 2, y + (sz == 2 ? 7 : 10));
    gTft.print(title);

    gTft.setTextSize(1);
    gTft.getTextBounds(safeSub, 0, 0, &x1, &y1, &tw, &th);
    gTft.setTextColor(TOF_COL_SUBTEXT, bgCol);
    gTft.setCursor(x + (w - (int16_t)tw) / 2, y + 28);
    gTft.print(safeSub);
}

static void updateGaugeUI(bool hasValid, bool outOfRange, float distCm) {
    uint16_t arcCol = TOF_COL_ACTIVE;
    if (gPresence == STATE_ERROR) {
        arcCol = TOF_COL_ERROR;
    } else if (gPresence == STATE_SEARCHING || gPresence == STATE_WAITING) {
        arcCol = TOF_COL_WARN;
    } else if (gPresence == STATE_NONE) {
        arcCol = TOF_COL_CLEAR_ACC;
    }

    int targetSegs = 0;
    if (hasValid && gPresence != STATE_ERROR) {
        float clamped = distCm;
        if (clamped < 0.0f) clamped = 0.0f;
        if (clamped > gMaxRangeCm) clamped = gMaxRangeCm;
        targetSegs = (int)lroundf((clamped / gMaxRangeCm) * GAUGE_SEGS);
        if (targetSegs > GAUGE_SEGS) targetSegs = GAUGE_SEGS;
    }

    // Incrementally update only changed segments (or repaint active segments if color changed)
    if (gDrawnSegments < 0) {
        for (int i = 0; i < GAUGE_SEGS; ++i) {
            drawGaugeSegment(i, (i < targetSegs) ? arcCol : TOF_COL_INACTIVE);
        }
        gDrawnSegments = targetSegs;
        gDrawnArcColor = arcCol;
    } else {
        if (arcCol != gDrawnArcColor) {
            for (int i = 0; i < targetSegs; ++i) drawGaugeSegment(i, arcCol);
            for (int i = targetSegs; i < gDrawnSegments; ++i) drawGaugeSegment(i, TOF_COL_INACTIVE);
            gDrawnArcColor = arcCol;
            gDrawnSegments = targetSegs;
        } else if (targetSegs > gDrawnSegments) {
            for (int i = gDrawnSegments; i < targetSegs; ++i) drawGaugeSegment(i, arcCol);
            gDrawnSegments = targetSegs;
        } else if (targetSegs < gDrawnSegments) {
            for (int i = targetSegs; i < gDrawnSegments; ++i) drawGaugeSegment(i, TOF_COL_INACTIVE);
            gDrawnSegments = targetSegs;
        }
    }

    // Update scale right label if max range changed (200 cm vs 400 cm)
    char maxStr[16];
    snprintf(maxStr, sizeof(maxStr), "%.0f cm", gMaxRangeCm);
    if (strcmp(maxStr, gDrawnMaxStr) != 0) {
        snprintf(gDrawnMaxStr, sizeof(gDrawnMaxStr), "%s", maxStr);
        gTft.fillRect(166, 152, 60, 12, TOF_COL_CARD);
        gTft.setTextSize(1);
        gTft.setTextColor(TOF_COL_SUBTEXT, TOF_COL_CARD);
        gTft.setCursor(178, 154);
        gTft.print(maxStr);
    }

    // Update central numeric readout only when formatted string changes
    char valStr[16];
    if (!hasValid && !outOfRange) {
        snprintf(valStr, sizeof(valStr), "--.-");
    } else if (outOfRange) {
        snprintf(valStr, sizeof(valStr), ">%.0f", gMaxRangeCm);
    } else {
        snprintf(valStr, sizeof(valStr), "%.1f", distCm);
    }

    if (strcmp(valStr, gDrawnValStr) != 0) {
        snprintf(gDrawnValStr, sizeof(gDrawnValStr), "%s", valStr);
        gTft.fillRect(62, 108, 116, 28, TOF_COL_CARD);
        int16_t x1, y1;
        uint16_t tw, th;
        gTft.setTextWrap(false);
        gTft.setTextSize(3);
        gTft.getTextBounds(valStr, 0, 0, &x1, &y1, &tw, &th);
        gTft.setTextColor(gPresence == STATE_ERROR ? TOF_COL_ERROR : TOF_COL_TEXT, TOF_COL_CARD);
        gTft.setCursor(GAUGE_CX - (int16_t)(tw / 2), 112);
        gTft.print(valStr);
    }
}

static void renderStaticDashboard() {
    gTft.fillScreen(TOF_COL_BG);

    // Gauge container card (y = 46..169)
    gTft.fillRoundRect(8, 46, 224, 124, 10, TOF_COL_CARD);
    gTft.drawRoundRect(8, 46, 224, 124, 10, TOF_COL_INACTIVE);

    // Draw inactive semicircular track + static "cm" + "0 cm"
    gDrawnSegments   = -1;
    gDrawnValStr[0]  = '\0';
    gDrawnMaxStr[0]  = '\0';
    gDrawnHeadState  = (PresenceState)255;
    gDrawnPresState  = (PresenceState)255;

    gTft.setTextWrap(false);
    gTft.setTextSize(1);
    gTft.setTextColor(TOF_COL_SUBTEXT, TOF_COL_CARD);
    gTft.setCursor(114, 141);
    gTft.print("cm");
    gTft.setCursor(20, 154);
    gTft.print("0 cm");

    // 2x2 Info Cards Grid (y = 222..298)
    char threshStr[16];
    snprintf(threshStr, sizeof(threshStr), "%.0f cm", gThreshOnCm);
    drawStaticInfoCard(8,   222, 108, 36, "ENDERECO I2C", "0x29",    TOF_COL_CLEAR_ACC);
    drawStaticInfoCard(124, 222, 108, 36, "LIMITE PRES.", threshStr, TOF_COL_ACTIVE);
    drawStaticInfoCard(8,   263, 108, 36, "SDA",          "GPIO1",   TOF_COL_WARN);
    drawStaticInfoCard(124, 263, 108, 36, "SCL",          "GPIO2",   TOF_COL_WARN);

    // Footer (y = 304..319)
    gTft.setTextSize(1);
    gTft.setTextColor(TOF_COL_SUBTEXT, TOF_COL_BG);
    gTft.setCursor(26, 306);
    gTft.print("ESP32-S3 . ILI9341 . 240 x 320");

    // Populate initial dynamic widgets immediately BEFORE touching I2C
    updateHeaderUI();
    updateGaugeUI(false, false, 0.0f);
    updatePresenceUI("Inicializando I2C...");

    Serial.println("[TFT] Dashboard rendered");
}

// ============================================================================
// 4. Non-Blocking Measurement, Presence Hysteresis & Serial CLI
// ============================================================================
static uint32_t gLastMeasureMs   = 0;
static uint32_t gLastReconnectMs = 0;
static uint32_t gLastLogMs       = 0;
static String   gCmdBuf;

static const char* presenceName(PresenceState s) {
    switch (s) {
        case STATE_DETECTED:  return "DETECTED";
        case STATE_NONE:      return "NONE";
        case STATE_ERROR:     return "ERROR";
        case STATE_WAITING:   return "WAITING";
        default:              return "SEARCHING";
    }
}

static void applyPresenceHysteresis(bool valid, bool outOfRange, float cm) {
    if (!valid && !outOfRange) {
        // Invalid reading must NOT automatically clear presence
        if (!gHasEverRead) gPresence = STATE_WAITING;
        return;
    }

    if (outOfRange || cm > gThreshOffCm) {
        gConsecFar++;
        gConsecNear = 0;
        if (gConsecFar >= 2 || !gHasEverRead) gPresence = STATE_NONE;
    } else if (cm <= gThreshOnCm) {
        gConsecNear++;
        gConsecFar = 0;
        if (gConsecNear >= 2) gPresence = STATE_DETECTED;
    } else {
        // Hysteresis band (60..65 cm): preserve previous state
        gConsecNear = 0;
        gConsecFar  = 0;
        if (!gHasEverRead) gPresence = STATE_NONE;
    }
    gHasEverRead = true;
}

static void pollSensorOnce() {
    bool valid      = false;
    bool outOfRange = false;
    bool commErr    = false;
    uint16_t rawMm  = 0;
    float filtCm    = 0.0f;
    char subText[48] = "";

    if (gModel == MODEL_VL53L0X) {
        rawMm = gL0x.readRangeContinuousMillimeters();
        bool to = gL0x.timeoutOccurred();
        if (to || rawMm == 65535) {
            commErr = true;
            snprintf(gErrorMsg, sizeof(gErrorMsg), to ? "VL53L0X timeout" : "VL53L0X erro I2C");
        } else if (rawMm >= 8190 || rawMm > 2100) {
            outOfRange = true;
            filtCm     = gMaxRangeCm;
            snprintf(subText, sizeof(subText), "Fora de alcance (>200 cm)");
        } else {
            valid  = true;
            filtCm = pushMedian(rawMm / 10.0f);
            snprintf(subText, sizeof(subText), "%u mm | %.1f cm", (unsigned)rawMm, filtCm);
        }
    } else if (gModel == MODEL_VL53L1X) {
        rawMm = gL1x.read(true);
        bool to = gL1x.timeoutOccurred();
        if (to) {
            commErr = true;
            snprintf(gErrorMsg, sizeof(gErrorMsg), "VL53L1X timeout");
        } else {
            VL53L1X::RangeStatus st = gL1x.ranging_data.range_status;
            if (st == VL53L1X::RangeValid || st == VL53L1X::RangeValidMinRangeClipped) {
                valid  = true;
                filtCm = pushMedian(rawMm / 10.0f);
                if (filtCm > gMaxRangeCm) filtCm = gMaxRangeCm;
                snprintf(subText, sizeof(subText), "%u mm | %.1f cm", (unsigned)rawMm, filtCm);
            } else if (st == VL53L1X::SignalFail || st == VL53L1X::OutOfBoundsFail ||
                       st == VL53L1X::WrapTargetFail) {
                outOfRange = true;
                filtCm     = gMaxRangeCm;
                snprintf(subText, sizeof(subText), "Fora de alcance (>400 cm)");
            } else {
                snprintf(subText, sizeof(subText), "Leitura invalida (%d)", (int)st);
            }
        }
    } else {
        commErr = true;
    }

    if (commErr) {
        gConsecErr++;
        Serial.printf("[WARN] %s (err #%u)\n", gErrorMsg, (unsigned)gConsecErr);
        if (gConsecErr >= 3) {
            gSensorReady = false;
            gPresence    = STATE_ERROR;
            gLastReconnectMs = millis();
            updateHeaderUI();
            updateGaugeUI(false, false, 0.0f);
            updatePresenceUI(gErrorMsg);
        }
        return;
    }

    gConsecErr = 0;
    applyPresenceHysteresis(valid, outOfRange, filtCm);
    updateHeaderUI();
    updateGaugeUI(valid, outOfRange, filtCm);
    updatePresenceUI(subText);

    if (millis() - gLastLogMs >= TOF_SERIAL_LOG_INTERVAL_MS) {
        gLastLogMs = millis();
        if (valid) {
            Serial.printf("[DISTANCE] %u mm (%.1f cm)\n", (unsigned)rawMm, filtCm);
        } else if (outOfRange) {
            Serial.printf("[DISTANCE] OUT_OF_RANGE (> %.0f cm)\n", gMaxRangeCm);
        } else {
            Serial.printf("[DISTANCE] INVALID (%s)\n", subText);
        }
        Serial.printf("[PRESENCE] %s\n", presenceName(gPresence));
    }
}

static void handleSerialCmd(String cmd) {
    cmd.trim();
    cmd.toLowerCase();
    if (cmd.length() == 0) return;

    Serial.printf("[CMD] > %s\n", cmd.c_str());
    if (cmd == "help" || cmd == "?") {
        Serial.println("Commands: help | info | scan | reinit | rot 0|1|2|3 | bgr | invert | threshold <cm>");
    } else if (cmd == "info") {
        Serial.printf("[INFO] %s | TFT=%dx%d Rot=%u BGR=%d | Model=%s Ready=%d RegC0=0x%02X Reg010F=0x%04X\n",
                      ESP.getChipModel(), gTft.width(), gTft.height(), (unsigned)gRot, gBgr ? 1 : 0,
                      gModelLabel, gSensorReady ? 1 : 0, gRegC0, (unsigned)gReg010F);
    } else if (cmd == "scan" || cmd == "reinit") {
        gPresence = STATE_SEARCHING;
        snprintf(gModelLabel, sizeof(gModelLabel), "BUSCANDO...");
        updateHeaderUI();
        updatePresenceUI("Reidentificando sensor...");
        initI2cAndDetectSensor();
        updateHeaderUI();
        updateGaugeUI(false, false, 0.0f);
        updatePresenceUI(gErrorMsg);
    } else if (cmd == "rot 0" || cmd == "rot 1" || cmd == "rot 2" || cmd == "rot 3") {
        gRot = (uint8_t)(cmd.charAt(4) - '0');
        gTft.setRotation(gRot);
        applyDisplayMadctl();
        syncDisplayFullWindow();
        renderStaticDashboard();
    } else if (cmd == "bgr") {
        gBgr = !gBgr;
        applyDisplayMadctl();
        Serial.printf("[TFT] BGR=%d\n", gBgr ? 1 : 0);
    } else if (cmd == "invert") {
        gInvert = !gInvert;
        gTft.invertDisplay(gInvert);
        Serial.printf("[TFT] Invert=%d\n", gInvert ? 1 : 0);
    } else if (cmd.startsWith("threshold ")) {
        float v = cmd.substring(10).toFloat();
        if (v >= 10.0f && v <= 350.0f) {
            gThreshOnCm  = v;
            gThreshOffCm = v + 5.0f;
            char buf[16];
            snprintf(buf, sizeof(buf), "%.0f cm", gThreshOnCm);
            drawStaticInfoCard(124, 222, 108, 36, "LIMITE PRES.", buf, TOF_COL_ACTIVE);
            Serial.printf("[TOF] Threshold=%.0f cm (hysteresis %.0f cm)\n", gThreshOnCm, gThreshOffCm);
        }
    } else {
        Serial.printf("[ERR] Unknown command '%s'\n", cmd.c_str());
    }
}

// ============================================================================
// 5. Entry Points called by src/main.cpp when FIRMWARE_MODE_TOF == 1
// ============================================================================
void tofModeSetup() {
    Serial.begin(115200);
    uint32_t t0 = millis();
    while (!Serial && (millis() - t0 < 1200)) delay(10);

    Serial.println();
    Serial.println("============================================================");
    Serial.println("[BOOT] Starting firmware 9");
    Serial.printf("[BOOT] %s N16R8 | v%s\n", ESP.getChipModel(), FIRMWARE_VERSION);
    Serial.println("============================================================");

    // STAGE 1: Display MUST initialize and render static dashboard BEFORE I2C starts
    initDisplayStage1();
    renderStaticDashboard();

    // STAGE 2: I2C scan, ST register autodetection, driver init (non-blocking if absent)
    if (initI2cAndDetectSensor()) {
        updateHeaderUI();
        updateGaugeUI(false, false, 0.0f);
        updatePresenceUI("Aguardando leitura...");
        pollSensorOnce();
    } else {
        updateHeaderUI();
        updateGaugeUI(false, false, 0.0f);
        updatePresenceUI(gErrorMsg);
    }

    gLastReconnectMs = millis();
    gLastMeasureMs   = millis();
}

void tofModeLoop() {
    while (Serial.available() > 0) {
        char c = (char)Serial.read();
        if (c == '\r') continue;
        if (c == '\n') {
            handleSerialCmd(gCmdBuf);
            gCmdBuf = "";
        } else if (gCmdBuf.length() < 64) {
            gCmdBuf += c;
        }
    }

    uint32_t now = millis();

    if (!gSensorReady) {
        if (now - gLastReconnectMs >= TOF_RECONNECT_INTERVAL_MS) {
            gLastReconnectMs = now;
            gPresence = STATE_SEARCHING;
            snprintf(gModelLabel, sizeof(gModelLabel), "BUSCANDO...");
            updateHeaderUI();
            updatePresenceUI("Tentando reconectar 0x29...");

            if (initI2cAndDetectSensor()) {
                updateHeaderUI();
                updatePresenceUI("Sensor recuperado!");
                pollSensorOnce();
            } else {
                updateHeaderUI();
                updateGaugeUI(false, false, 0.0f);
                updatePresenceUI(gErrorMsg);
            }
        }
        delay(10);
        return;
    }

    if (now - gLastMeasureMs >= TOF_MEASURE_INTERVAL_MS) {
        gLastMeasureMs = now;
        pollSensorOnce();
    }
    delay(5);
}

#endif // FIRMWARE_MODE_TOF
