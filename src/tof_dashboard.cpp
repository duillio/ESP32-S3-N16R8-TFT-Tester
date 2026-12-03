#if defined(FIRMWARE_MODE_TOF) && FIRMWARE_MODE_TOF

#include "tof_dashboard.h"
#include "hardware_config.h"
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ILI9341.h>
#include <math.h>

// Exact color palette from specification (RGB565)
static constexpr uint16_t COL_BG          = 0x10C4; // #151A23
static constexpr uint16_t COL_CARD        = 0x2167; // #202C39
static constexpr uint16_t COL_BORDER      = 0x320A; // #344254
static constexpr uint16_t COL_TEXT        = 0xF7BF; // #F5F7FA
static constexpr uint16_t COL_SUBTEXT     = 0x9D78; // #9DAEC1
static constexpr uint16_t COL_PRESENT     = 0x4EF0; // #4ADE80
static constexpr uint16_t COL_PRESENT_BG  = 0x11C5; // #173B2B
static constexpr uint16_t COL_GAUGE_OFF   = 0x320A; // #344254
static constexpr uint16_t COL_WARN        = 0xFDE4; // #FBBF24
static constexpr uint16_t COL_ERROR       = 0xEA28; // #EF4444
static constexpr uint16_t COL_CLEAR_ACC   = 0x3DFB; // #38BDF8
static constexpr uint16_t COL_CLEAR_BG    = 0x1188; // deep slate-blue

// Same hardware geometry class proven on the user's display:
// rot 1 (MADCTL=0x20, RGB) -> 240x320 Portrait (14-pin header at top)
class TofPortraitILI9341 : public Adafruit_ILI9341 {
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

static TofPortraitILI9341 gTft(&SPI, TFT_DC, TFT_CS, TFT_RST);

// Off-screen sprite for the semicircular gauge (224x126 -> ~56 KB, zero flicker!)
static constexpr int16_t GAUGE_X = 8;
static constexpr int16_t GAUGE_Y = 46;
static constexpr int16_t GAUGE_W = 224;
static constexpr int16_t GAUGE_H = 124;
static GFXcanvas16* gGaugeCanvas = nullptr;

static uint8_t gTftRot    = 1;     // Portrait 240x320
static bool    gTftBgr    = false; // RGB order proven on user's panel
static bool    gTftInvert = false;

// Dirty-state caches so we never redraw unchanged cards
static char             gLastHeaderModel[24] = "";
static TofPresenceState gLastHeaderState     = (TofPresenceState)255;
static bool             gLastHeaderRecon     = false;
static TofPresenceState gLastPresState       = (TofPresenceState)255;
static bool             gLastPresRecon       = false;
static char             gLastPresDetail[40]  = "";
static float            gLastThresholdDrawn  = -1.0f;

static const char* const BOOT_STEP_LABELS[8] = {
    "Inicializando ESP32-S3",
    "Inicializando display ILI9341",
    "Verificando comunicacao I2C",
    "Detectando sensor ToF",
    "Identificando modelo",
    "Carregando driver",
    "Validando sensor",
    "Iniciando monitoramento"
};

static void applyMadctl() {
    uint8_t madctl = 0x00;
    switch (gTftRot & 0x03) {
        case 0: madctl = 0x40; break;
        case 1: madctl = 0x20; break;
        case 2: madctl = 0x80; break;
        case 3: madctl = 0xE0; break;
    }
    if (gTftBgr) madctl |= 0x08;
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

void tofDisplayInit() {
    // Deselect shared SPI CS pins (never touch GPIO1/GPIO2 I2C)
    pinMode(TFT_CS, OUTPUT);   digitalWrite(TFT_CS, HIGH);
    pinMode(TOUCH_CS, OUTPUT); digitalWrite(TOUCH_CS, HIGH);
    pinMode(SD_CS, OUTPUT);    digitalWrite(SD_CS, HIGH);
    pinMode(TFT_DC, OUTPUT);   digitalWrite(TFT_DC, HIGH);
    pinMode(TFT_RST, OUTPUT);  digitalWrite(TFT_RST, HIGH);

    // Physical reset
    delay(15);
    digitalWrite(TFT_RST, LOW);
    delay(25);
    digitalWrite(TFT_RST, HIGH);
    delay(120);

    SPI.end();
    delay(10);
    SPI.begin(TFT_SCLK, TFT_MISO, TFT_MOSI, -1);

    gTft.begin(TFT_SPI_FREQUENCY);
    SPI.begin(TFT_SCLK, TFT_MISO, TFT_MOSI, -1);
    applySanityRegs();

    // Clear full GRAM before setting Portrait 240x320
    gTftRot = 1;
    gTft.setRotation(gTftRot);
    gTft.invertDisplay(gTftInvert);
    applyMadctl();
    syncFullWindow();
    gTft.fillScreen(COL_BG);

    if (!gGaugeCanvas) {
        gGaugeCanvas = new GFXcanvas16(GAUGE_W, GAUGE_H);
    }

    Serial.println("[DISPLAY] ILI9341 initialized");
    Serial.printf("[DISPLAY] Resolution: %dx%d\n", gTft.width(), gTft.height());
    Serial.println("[DISPLAY] Orientation: Portrait");
}

void tofDisplaySetRotation(uint8_t rot) {
    gTftRot = rot & 0x03;
    gTft.setRotation(gTftRot);
    applyMadctl();
    syncFullWindow();
    gLastHeaderState = (TofPresenceState)255;
    gLastPresState   = (TofPresenceState)255;
    gLastThresholdDrawn = -1.0f;
    tofDrawDashboardStatic();
    Serial.printf("[DISPLAY] Rotation set to %u (%dx%d)\n",
                  (unsigned)gTftRot, gTft.width(), gTft.height());
}

void tofDisplayToggleBgr() {
    gTftBgr = !gTftBgr;
    applyMadctl();
    Serial.printf("[DISPLAY] Color order: %s\n", gTftBgr ? "BGR" : "RGB");
}

void tofDisplayToggleInvert() {
    gTftInvert = !gTftInvert;
    gTft.invertDisplay(gTftInvert);
    Serial.printf("[DISPLAY] Inversion: %s\n", gTftInvert ? "ON" : "OFF");
}

// ----------------------------------------------------------------------------
// Boot Screen (8 Real Steps)
// ----------------------------------------------------------------------------
void tofDrawBootScreen() {
    gTft.fillScreen(COL_BG);
    gTft.fillRoundRect(8, 8, 224, 42, 8, COL_CARD);
    gTft.drawRoundRect(8, 8, 224, 42, 8, COL_BORDER);
    gTft.setTextWrap(false);
    gTft.setTextSize(1);
    gTft.setTextColor(COL_CLEAR_ACC, COL_CARD);
    gTft.setCursor(20, 16);
    gTft.print("ESP32-S3 N16R8 INSTRUMENT");
    gTft.setTextColor(COL_TEXT, COL_CARD);
    gTft.setCursor(20, 32);
    gTft.print("ToF VL53L0X / VL53L1X AUTO");

    for (uint8_t i = 0; i < 8; ++i) {
        tofUpdateBootStep(i, STEP_PENDING, nullptr);
    }

    // Footer
    gTft.setTextSize(1);
    gTft.setTextColor(COL_SUBTEXT, COL_BG);
    gTft.setCursor(32, 304);
    gTft.print("ESP32-S3 . ILI9341 . 240x320");
}

void tofUpdateBootStep(uint8_t stepIdx, TofBootStepStatus status, const char* detail) {
    if (stepIdx >= 8) return;
    int16_t y = 60 + stepIdx * 28;
    gTft.fillRoundRect(10, y, 220, 23, 5, COL_CARD);

    uint16_t dotCol = COL_GAUGE_OFF;
    uint16_t txtCol = COL_SUBTEXT;
    const char* tag = "...";

    switch (status) {
        case STEP_RUNNING: dotCol = COL_WARN;    txtCol = COL_TEXT;  tag = "RUN"; break;
        case STEP_OK:      dotCol = COL_PRESENT; txtCol = COL_TEXT;  tag = "OK";  break;
        case STEP_WARN:    dotCol = COL_WARN;    txtCol = COL_WARN;  tag = "WRN"; break;
        case STEP_FAIL:    dotCol = COL_ERROR;   txtCol = COL_ERROR; tag = "ERR"; break;
        default: break;
    }

    gTft.fillCircle(22, y + 11, 4, dotCol);
    gTft.setTextSize(1);
    gTft.setTextWrap(false);
    gTft.setTextColor(txtCol, COL_CARD);
    gTft.setCursor(32, y + 7);
    gTft.print(detail ? detail : BOOT_STEP_LABELS[stepIdx]);

    gTft.setTextColor(dotCol, COL_CARD);
    gTft.setCursor(206, y + 7);
    gTft.print(tag);
}

// ----------------------------------------------------------------------------
// Main Portrait 240x320 Dashboard
// ----------------------------------------------------------------------------
static void drawInfoCard(int16_t x, int16_t y, int16_t w, int16_t h,
                         const char* label, const char* value, uint16_t accent) {
    gTft.fillRoundRect(x, y, w, h, 8, COL_CARD);
    gTft.drawRoundRect(x, y, w, h, 8, COL_BORDER);
    gTft.fillRect(x + 2, y + 8, 3, h - 16, accent);

    gTft.setTextWrap(false);
    gTft.setTextSize(1);
    gTft.setTextColor(COL_SUBTEXT, COL_CARD);
    gTft.setCursor(x + 11, y + 6);
    gTft.print(label);

    gTft.setTextSize(2);
    gTft.setTextColor(COL_TEXT, COL_CARD);
    gTft.setCursor(x + 11, y + 18);
    gTft.print(value);
}

void tofDrawDashboardStatic() {
    gTft.fillScreen(COL_BG);

    // 2x2 Info Cards Grid (y = 222..298)
    drawInfoCard(8,   222, 108, 36, "ENDERECO I2C", "0x29",  COL_CLEAR_ACC);
    drawInfoCard(124, 222, 108, 36, "LIMITE PRES.", "60 cm", COL_PRESENT);
    drawInfoCard(8,   263, 108, 36, "I2C SDA",      "GPIO1", COL_WARN);
    drawInfoCard(124, 263, 108, 36, "I2C SCL",      "GPIO2", COL_WARN);

    // Footer (y = 304..319)
    gTft.setTextSize(1);
    gTft.setTextColor(COL_SUBTEXT, COL_BG);
    gTft.setCursor(28, 306);
    gTft.print("ESP32-S3 . ILI9341 . 240 x 320");

    // Invalidate dynamic caches so next update draws immediately
    gLastHeaderState    = (TofPresenceState)255;
    gLastPresState      = (TofPresenceState)255;
    gLastThresholdDrawn = tofGetPresenceThreshold();
}

void tofUpdateDashboardThreshold(float thresholdCm) {
    if (fabsf(thresholdCm - gLastThresholdDrawn) < 0.1f) return;
    gLastThresholdDrawn = thresholdCm;
    char val[16];
    snprintf(val, sizeof(val), "%.0f cm", thresholdCm);
    drawInfoCard(124, 222, 108, 36, "LIMITE PRES.", val, COL_PRESENT);
}

void tofUpdateDashboardHeader(const char* modelName, TofPresenceState state, bool reconnecting) {
    if (state == gLastHeaderState && reconnecting == gLastHeaderRecon &&
        strncmp(modelName, gLastHeaderModel, sizeof(gLastHeaderModel)) == 0) {
        return;
    }
    snprintf(gLastHeaderModel, sizeof(gLastHeaderModel), "%s", modelName);
    gLastHeaderState = state;
    gLastHeaderRecon = reconnecting;

    // Header card (y = 6..40)
    gTft.fillRoundRect(8, 6, 224, 34, 8, COL_CARD);
    gTft.drawRoundRect(8, 6, 224, 34, 8, COL_BORDER);

    // Status LED dot
    uint16_t ledCol = COL_PRESENT;
    if (state == PRESENCE_ERROR) {
        ledCol = COL_ERROR;
    } else if (reconnecting || state == PRESENCE_WAITING) {
        ledCol = COL_WARN;
    }
    gTft.fillCircle(20, 23, 5, ledCol);

    // Title
    gTft.setTextWrap(false);
    gTft.setTextSize(1);
    gTft.setTextColor(COL_TEXT, COL_CARD);
    gTft.setCursor(31, 13);
    gTft.print("ToF DISTANCE SENSOR");

    // Model badge on second line
    gTft.setTextColor(COL_SUBTEXT, COL_CARD);
    gTft.setCursor(31, 26);
    gTft.print("MODELO: ");
    gTft.setTextColor(ledCol, COL_CARD);
    gTft.print(modelName);
}

static void drawThickArc(GFXcanvas16* c, int16_t cx, int16_t cy,
                         int16_t rOuter, int16_t rInner,
                         float startDeg, float endDeg, uint16_t color) {
    // 180 deg = left, 90 deg = top, 0 deg = right
    const float stepDeg = 1.5f;
    for (float deg = startDeg; deg >= endDeg; deg -= stepDeg) {
        float rad = deg * 0.0174532925f;
        float cs  = cosf(rad);
        float sn  = sinf(rad);
        for (int16_t r = rInner; r <= rOuter; ++r) {
            int16_t px = cx + (int16_t)lroundf(cs * r);
            int16_t py = cy - (int16_t)lroundf(sn * r);
            c->drawPixel(px, py, color);
        }
    }
}

void tofUpdateDashboardGauge(float displayCm, float maxRangeCm, bool hasValue, bool outOfRange,
                             TofPresenceState state, bool reconnecting) {
    if (!gGaugeCanvas) return;
    if (maxRangeCm < 50.0f) maxRangeCm = 200.0f;

    gGaugeCanvas->fillScreen(COL_BG);
    gGaugeCanvas->fillRoundRect(0, 0, GAUGE_W, GAUGE_H, 10, COL_CARD);
    gGaugeCanvas->drawRoundRect(0, 0, GAUGE_W, GAUGE_H, 10, COL_BORDER);

    const int16_t cx = GAUGE_W / 2;
    const int16_t cy = 96;
    const int16_t rOuter = 82;
    const int16_t rInner = 68;

    // Inactive background semicircle (180 -> 0 deg)
    drawThickArc(gGaugeCanvas, cx, cy, rOuter, rInner, 180.0f, 0.0f, COL_GAUGE_OFF);

    // Subtle tick marks at 0%, 25%, 50%, 75%, 100%
    for (int i = 0; i <= 4; ++i) {
        float deg = 180.0f - (i * 45.0f);
        float rad = deg * 0.0174532925f;
        int16_t x0 = cx + (int16_t)lroundf(cosf(rad) * (rInner - 5));
        int16_t y0 = cy - (int16_t)lroundf(sinf(rad) * (rInner - 5));
        int16_t x1 = cx + (int16_t)lroundf(cosf(rad) * (rInner - 1));
        int16_t y1 = cy - (int16_t)lroundf(sinf(rad) * (rInner - 1));
        gGaugeCanvas->drawLine(x0, y0, x1, y1, COL_SUBTEXT);
    }

    // Active arc color based on real sensor state
    uint16_t activeCol = COL_CLEAR_ACC;
    if (state == PRESENCE_ERROR) {
        activeCol = COL_ERROR;
    } else if (reconnecting || state == PRESENCE_WAITING) {
        activeCol = COL_WARN;
    } else if (state == PRESENCE_DETECTED) {
        activeCol = COL_PRESENT;
    }

    if (hasValue && state != PRESENCE_ERROR) {
        float clamped = displayCm;
        if (clamped < 0.0f) clamped = 0.0f;
        if (clamped > maxRangeCm) clamped = maxRangeCm;
        float ratio = clamped / maxRangeCm;
        float sweepEnd = 180.0f - (ratio * 180.0f);
        if (sweepEnd < 0.0f) sweepEnd = 0.0f;
        if (ratio > 0.005f) {
            drawThickArc(gGaugeCanvas, cx, cy, rOuter, rInner, 180.0f, sweepEnd, activeCol);
        }
        // Bright indicator tip on arc
        float tipRad = sweepEnd * 0.0174532925f;
        int16_t tx = cx + (int16_t)lroundf(cosf(tipRad) * ((rOuter + rInner) / 2));
        int16_t ty = cy - (int16_t)lroundf(sinf(tipRad) * ((rOuter + rInner) / 2));
        gGaugeCanvas->fillCircle(tx, ty, 5, COL_TEXT);
        gGaugeCanvas->drawCircle(tx, ty, 6, activeCol);
    }

    // Center large distance readout
    char valStr[16];
    if (state == PRESENCE_ERROR) {
        snprintf(valStr, sizeof(valStr), "ERRO");
    } else if (!hasValue && !outOfRange) {
        snprintf(valStr, sizeof(valStr), "--.-");
    } else if (outOfRange) {
        snprintf(valStr, sizeof(valStr), ">%.0f", maxRangeCm);
    } else {
        snprintf(valStr, sizeof(valStr), "%.1f", displayCm);
    }

    int16_t x1, y1;
    uint16_t tw, th;
    gGaugeCanvas->setTextWrap(false);
    gGaugeCanvas->setTextSize(3);
    gGaugeCanvas->getTextBounds(valStr, 0, 0, &x1, &y1, &tw, &th);
    gGaugeCanvas->setTextColor(state == PRESENCE_ERROR ? COL_ERROR : COL_TEXT);
    gGaugeCanvas->setCursor(cx - (int16_t)(tw / 2), 62);
    gGaugeCanvas->print(valStr);

    // Unit label ("cm")
    const char* unitStr = (state == PRESENCE_ERROR) ? "sem sinal" : "cm";
    gGaugeCanvas->setTextSize(1);
    gGaugeCanvas->getTextBounds(unitStr, 0, 0, &x1, &y1, &tw, &th);
    gGaugeCanvas->setTextColor(COL_SUBTEXT);
    gGaugeCanvas->setCursor(cx - (int16_t)(tw / 2), 92);
    gGaugeCanvas->print(unitStr);

    // Scale labels (0 .. maxRange)
    gGaugeCanvas->setTextColor(COL_SUBTEXT);
    gGaugeCanvas->setCursor(16, 108);
    gGaugeCanvas->print("0 cm");

    char maxLbl[16];
    snprintf(maxLbl, sizeof(maxLbl), "%.0f cm", maxRangeCm);
    gGaugeCanvas->getTextBounds(maxLbl, 0, 0, &x1, &y1, &tw, &th);
    gGaugeCanvas->setCursor(GAUGE_W - (int16_t)tw - 14, 108);
    gGaugeCanvas->print(maxLbl);

    // Atomic SPI push of sprite -> zero flicker!
    gTft.drawRGBBitmap(GAUGE_X, GAUGE_Y, gGaugeCanvas->getBuffer(), GAUGE_W, GAUGE_H);
}

void tofUpdateDashboardPresence(TofPresenceState state, bool reconnecting, const char* detail) {
    const char* safeDetail = detail ? detail : "";
    if (state == gLastPresState && reconnecting == gLastPresRecon &&
        strncmp(safeDetail, gLastPresDetail, sizeof(gLastPresDetail)) == 0) {
        return;
    }
    gLastPresState = state;
    gLastPresRecon = reconnecting;
    snprintf(gLastPresDetail, sizeof(gLastPresDetail), "%s", safeDetail);

    uint16_t bgCol  = COL_CARD;
    uint16_t fgCol  = COL_SUBTEXT;
    uint16_t brdCol = COL_BORDER;
    const char* headline = "AGUARDANDO LEITURA";

    if (state == PRESENCE_DETECTED) {
        bgCol    = COL_PRESENT_BG;
        fgCol    = COL_PRESENT;
        brdCol   = COL_PRESENT;
        headline = "PRESENCA DETECTADA";
    } else if (state == PRESENCE_NONE) {
        bgCol    = COL_CLEAR_BG;
        fgCol    = COL_CLEAR_ACC;
        brdCol   = COL_CLEAR_ACC;
        headline = "SEM PRESENCA";
    } else if (state == PRESENCE_ERROR) {
        bgCol    = 0x3882; // dark crimson tint
        fgCol    = COL_ERROR;
        brdCol   = COL_ERROR;
        headline = "ERRO NO SENSOR";
    } else {
        bgCol    = COL_CARD;
        fgCol    = COL_WARN;
        brdCol   = COL_WARN;
        headline = reconnecting ? "RECONECTANDO..." : "AGUARDANDO LEITURA";
    }

    const int16_t px = 8, py = 175, pw = 224, ph = 42;
    gTft.fillRoundRect(px, py, pw, ph, 8, bgCol);
    gTft.drawRoundRect(px, py, pw, ph, 8, brdCol);

    int16_t x1, y1;
    uint16_t tw, th;
    gTft.setTextWrap(false);
    gTft.setTextSize(2);
    // Fit 18-char headline inside 224px (18*12=216 -> fits at size 2 if <= 17 chars, else size 1.5/1)
    uint8_t hSize = ((int16_t)strlen(headline) * 12 <= pw - 12) ? 2 : 1;
    gTft.setTextSize(hSize);
    gTft.getTextBounds(headline, 0, 0, &x1, &y1, &tw, &th);
    gTft.setTextColor(fgCol, bgCol);
    gTft.setCursor(px + (pw - (int16_t)tw) / 2, py + (hSize == 2 ? 7 : 10));
    gTft.print(headline);

    gTft.setTextSize(1);
    gTft.getTextBounds(safeDetail, 0, 0, &x1, &y1, &tw, &th);
    gTft.setTextColor(COL_SUBTEXT, bgCol);
    gTft.setCursor(px + (pw - (int16_t)tw) / 2, py + 28);
    gTft.print(safeDetail);
}

#endif // FIRMWARE_MODE_TOF
