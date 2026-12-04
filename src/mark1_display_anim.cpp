#if defined(FIRMWARE_MODE_MARK1_VOICE) && FIRMWARE_MODE_MARK1_VOICE

#include "mark1_modules.h"
#include <SPI.h>
#include <math.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ILI9341.h>

// Exact proven geometry & init sequence from Profile 1/9/10
class Mark1NativeILI9341 : public Adafruit_ILI9341 {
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

static Mark1NativeILI9341 gTft(&SPI, M1_TFT_DC, M1_TFT_CS, M1_TFT_RST);
static uint8_t gRot    = 1;     // Portrait 240x320 (as specified for Mark I)
static bool    gBgr    = false; // RGB proven on user's hardware
static bool    gInvert = false;

static constexpr uint16_t C_BLACK     = 0x0000;
static constexpr uint16_t C_WHITE     = 0xFFFF;
static constexpr uint16_t C_YELLOW    = 0xFFE0;
static constexpr uint16_t C_YELLOW_DK = 0xFD20;
static constexpr uint16_t C_EYE       = 0x1082;
static constexpr uint16_t C_CHEEK     = 0xFBA8;
static constexpr uint16_t C_TONGUE    = 0xF9CA;
static constexpr uint16_t C_MINT      = 0x4EF0;
static constexpr uint16_t C_CYAN      = 0x3DFB;
static constexpr uint16_t C_WARN      = 0xFDE4;
static constexpr uint16_t C_ERR       = 0xEA28;

static Mark1State gState           = MARK1_ALONE;
static Mark1State gDrawnState      = (Mark1State)255;
static uint8_t    gMouthLevel      = 0;
static uint8_t    gDrawnMouthLevel = 255;
static bool       gBlinkClosed     = false;
static uint32_t   gLastBlinkMs     = 0;
static uint32_t   gBlinkEndMs      = 0;
static uint32_t   gLastPageMs      = 0;
static char       gSpeechBuf[M1_MAX_TEXT_LEN + 1] = "";
static size_t     gSpeechPage      = 0;
static int16_t    gFaceCx = 120, gFaceCy = 112, gFaceR = 62;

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

static void syncWindow() {
    uint16_t maxX = (uint16_t)(gTft.width() - 1);
    uint16_t maxY = (uint16_t)(gTft.height() - 1);
    uint8_t c[4] = { 0, 0, (uint8_t)(maxX >> 8), (uint8_t)(maxX & 0xFF) };
    uint8_t r[4] = { 0, 0, (uint8_t)(maxY >> 8), (uint8_t)(maxY & 0xFF) };
    gTft.sendCommand(0x2A, c, 4);
    gTft.sendCommand(0x2B, r, 4);
}

static void applySanityRegs() {
    const uint8_t pixFmt = 0x55;
    gTft.sendCommand(0x3A, &pixFmt, 1);
    const uint8_t vscrDef[6] = { 0x00, 0x00, 0x01, 0x40, 0x00, 0x00 };
    gTft.sendCommand(0x33, vscrDef, 6);
    const uint8_t vscrAdd[2] = { 0x00, 0x00 };
    gTft.sendCommand(0x37, vscrAdd, 2);
    gTft.sendCommand(0x13);
    gTft.sendCommand(0x29);
}

static void computeGeometry() {
    int16_t w = gTft.width();
    int16_t h = gTft.height();
    gFaceCx = w / 2;
    gFaceR  = (h >= 300) ? 64 : 54;
    gFaceCy = (h >= 300) ? 108 : 88;
}

// Convert UTF-8 Portuguese accented characters to CP437 glyphs supported by Adafruit glcdfont
static void utf8ToDisplayLatin(const char* src, char* dst, size_t dstSize) {
    size_t j = 0;
    for (size_t i = 0; src[i] && j + 1 < dstSize; ++i) {
        uint8_t c = (uint8_t)src[i];
        if (c == 0xC3 && src[i + 1]) {
            uint8_t n = (uint8_t)src[++i];
            switch (n) {
                case 0xA1: dst[j++] = (char)0xA0; break; // á
                case 0xA0: dst[j++] = (char)0x85; break; // à
                case 0xA2: dst[j++] = (char)0x83; break; // â
                case 0xA3: dst[j++] = 'a';        break; // ã
                case 0xA9: dst[j++] = (char)0x82; break; // é
                case 0xAA: dst[j++] = (char)0x88; break; // ê
                case 0xAD: dst[j++] = (char)0xA1; break; // í
                case 0xB3: dst[j++] = (char)0xA2; break; // ó
                case 0xB4: dst[j++] = (char)0x93; break; // ô
                case 0xB5: dst[j++] = 'o';        break; // õ
                case 0xBA: dst[j++] = (char)0xA3; break; // ú
                case 0xA7: dst[j++] = (char)0x87; break; // ç
                case 0x81: case 0x80: case 0x82: case 0x83: dst[j++] = 'A'; break;
                case 0x89: case 0x8A: dst[j++] = (char)0x90; break; // É
                case 0x8D: dst[j++] = 'I'; break;
                case 0x93: case 0x94: case 0x95: dst[j++] = 'O'; break;
                case 0x9A: dst[j++] = 'U'; break;
                case 0x87: dst[j++] = (char)0x80; break; // Ç
                default:   dst[j++] = '?'; break;
            }
        } else if (c >= 0x20 && c < 0x7F) {
            dst[j++] = (char)c;
        }
    }
    dst[j] = '\0';
}

static void drawArcThick(int16_t cx, int16_t cy, int16_t r,
                         float a0, float a1, int16_t th, uint16_t col) {
    for (float d = a0; d <= a1; d += 3.0f) {
        float rad = d * 0.0174532925f;
        gTft.fillCircle(cx + (int16_t)lroundf(cosf(rad) * r),
                        cy + (int16_t)lroundf(sinf(rad) * r), th, col);
    }
}

static void drawHeadBase(Mark1State st) {
    int16_t antY = gFaceCy - gFaceR;
    uint16_t antCol = C_CYAN;
    if (st == MARK1_HAPPY || st == MARK1_SPEAKING) antCol = C_MINT;
    else if (st == MARK1_PROCESSING) antCol = C_WARN;
    else if (st == MARK1_AUDIO_ERROR) antCol = C_ERR;

    gTft.fillRect(gFaceCx - 3, antY - 14, 6, 15, C_YELLOW_DK);
    gTft.fillCircle(gFaceCx, antY - 17, 7, antCol);
    gTft.fillCircle(gFaceCx - 2, antY - 19, 2, C_WHITE);

    gTft.fillRoundRect(gFaceCx - gFaceR - 7, gFaceCy - 12, 10, 24, 4, C_YELLOW_DK);
    gTft.fillRoundRect(gFaceCx + gFaceR - 3, gFaceCy - 12, 10, 24, 4, C_YELLOW_DK);

    gTft.fillCircle(gFaceCx, gFaceCy, gFaceR, C_YELLOW);
    gTft.drawCircle(gFaceCx, gFaceCy, gFaceR, C_YELLOW_DK);
    gTft.drawCircle(gFaceCx, gFaceCy, gFaceR - 1, C_YELLOW_DK);

    if (st == MARK1_HAPPY || st == MARK1_SPEAKING) {
        gTft.fillCircle(gFaceCx - 32, gFaceCy + 10, 8, C_CHEEK);
        gTft.fillCircle(gFaceCx + 32, gFaceCy + 10, 8, C_CHEEK);
    }
}

static void drawEyes(Mark1State st, bool closed) {
    int16_t ox = 22;
    int16_t ey = gFaceCy - 14;
    gTft.fillCircle(gFaceCx - ox, ey, 14, C_YELLOW);
    gTft.fillCircle(gFaceCx + ox, ey, 14, C_YELLOW);

    if (closed) {
        gTft.fillRoundRect(gFaceCx - ox - 10, ey - 1, 20, 4, 2, C_EYE);
        gTft.fillRoundRect(gFaceCx + ox - 10, ey - 1, 20, 4, 2, C_EYE);
        return;
    }

    if (st == MARK1_HAPPY) {
        drawArcThick(gFaceCx - ox, ey + 6, 11, 205.0f, 335.0f, 2, C_EYE);
        drawArcThick(gFaceCx + ox, ey + 6, 11, 205.0f, 335.0f, 2, C_EYE);
    } else if (st == MARK1_PROCESSING) {
        gTft.fillCircle(gFaceCx - ox, ey - 2, 9, C_EYE);
        gTft.fillCircle(gFaceCx + ox, ey + 2, 7, C_EYE);
        gTft.fillCircle(gFaceCx - ox + 2, ey - 4, 3, C_WHITE);
        gTft.fillCircle(gFaceCx + ox + 2, ey, 2, C_WHITE);
    } else if (st == MARK1_ALONE) {
        // Half-closed friendly serious eyes
        gTft.fillCircle(gFaceCx - ox, ey, 8, C_EYE);
        gTft.fillCircle(gFaceCx + ox, ey, 8, C_EYE);
        gTft.fillRect(gFaceCx - ox - 10, ey - 10, 20, 6, C_YELLOW);
        gTft.fillRect(gFaceCx + ox - 10, ey - 10, 20, 6, C_YELLOW);
        gTft.fillRoundRect(gFaceCx - ox - 10, ey - 6, 20, 3, 1, C_YELLOW_DK);
        gTft.fillRoundRect(gFaceCx + ox - 10, ey - 6, 20, 3, 1, C_YELLOW_DK);
        gTft.fillCircle(gFaceCx - ox - 2, ey, 2, C_WHITE);
        gTft.fillCircle(gFaceCx + ox - 2, ey, 2, C_WHITE);
    } else {
        // Speaking / friendly bright eyes
        gTft.fillCircle(gFaceCx - ox, ey, 9, C_EYE);
        gTft.fillCircle(gFaceCx + ox, ey, 9, C_EYE);
        gTft.fillCircle(gFaceCx - ox - 3, ey - 3, 3, C_WHITE);
        gTft.fillCircle(gFaceCx + ox - 3, ey - 3, 3, C_WHITE);
    }
}

static void drawMouth(Mark1State st, uint8_t level) {
    int16_t my = gFaceCy + 18;
    gTft.fillRoundRect(gFaceCx - 28, my - 10, 56, 34, 8, C_YELLOW);

    if (st == MARK1_SPEAKING && gM1Cfg.animMouth) {
        int16_t rx = 10 + (level * 3);
        int16_t ry = 3 + (level * 3);
        gTft.fillRoundRect(gFaceCx - rx, my + 4 - ry, rx * 2, ry * 2, ry, C_EYE);
        if (level >= 2) {
            gTft.fillRoundRect(gFaceCx - (rx / 2), my + 4, rx, ry - 1, 3, C_TONGUE);
        }
    } else if (st == MARK1_HAPPY || st == MARK1_SPEAKING) {
        drawArcThick(gFaceCx, my - 6, 20, 22.0f, 158.0f, 3, C_EYE);
        drawArcThick(gFaceCx, my - 4, 13, 38.0f, 142.0f, 2, C_TONGUE);
    } else if (st == MARK1_PROCESSING) {
        gTft.fillCircle(gFaceCx + 6, my + 6, 6, C_EYE);
    } else if (st == MARK1_AUDIO_ERROR) {
        drawArcThick(gFaceCx, my + 16, 14, 210.0f, 330.0f, 2, C_EYE);
    } else {
        gTft.fillRoundRect(gFaceCx - 16, my + 4, 32, 5, 2, C_EYE);
    }
    gDrawnMouthLevel = level;
}

static void renderCaptionArea(const char* rawText, uint16_t color, uint8_t preferredSize) {
    int16_t w = gTft.width();
    int16_t h = gTft.height();
    int16_t topY = gFaceCy + gFaceR + 18;
    if (topY > h - 60) topY = h - 60;
    int16_t areaH = h - topY;
    gTft.fillRect(0, topY, w, areaH, C_BLACK);

    char clean[M1_MAX_TEXT_LEN + 1];
    utf8ToDisplayLatin(rawText, clean, sizeof(clean));

    uint8_t sz = preferredSize;
    int16_t charW = sz * 6;
    int16_t lineH = sz * 8 + 4;
    int16_t maxCols = (w - 16) / charW;
    if (maxCols < 8) maxCols = 8;

    // Word-wrap into lines
    String lines[16];
    int lineCount = 0;
    String cur = "";
    const char* p = clean;
    while (*p && lineCount < 16) {
        while (*p == ' ') p++;
        if (!*p) break;
        const char* start = p;
        while (*p && *p != ' ' && *p != '\n') p++;
        String tok(start, (unsigned)(p - start));
        if (cur.length() == 0) {
            cur = tok;
        } else if ((int)(cur.length() + 1 + tok.length()) <= maxCols) {
            cur += " ";
            cur += tok;
        } else {
            lines[lineCount++] = cur;
            cur = tok;
        }
        if (*p == '\n') {
            lines[lineCount++] = cur;
            cur = "";
            p++;
        }
    }
    if (cur.length() > 0 && lineCount < 16) lines[lineCount++] = cur;

    int maxVisibleLines = areaH / lineH;
    if (maxVisibleLines < 1) maxVisibleLines = 1;
    int totalPages = (lineCount + maxVisibleLines - 1) / maxVisibleLines;
    if (totalPages < 1) totalPages = 1;
    int page = (int)(gSpeechPage % (size_t)totalPages);
    int firstLine = page * maxVisibleLines;

    gTft.setTextWrap(false);
    gTft.setTextSize(sz);
    gTft.setTextColor(color, C_BLACK);

    for (int i = 0; i < maxVisibleLines && (firstLine + i) < lineCount; ++i) {
        const char* ln = lines[firstLine + i].c_str();
        int16_t x1, y1;
        uint16_t tw, th;
        gTft.getTextBounds(ln, 0, 0, &x1, &y1, &tw, &th);
        gTft.setCursor((w - (int16_t)tw) / 2, topY + 6 + i * lineH);
        gTft.print(ln);
    }
}

void m1DisplayInit() {
    pinMode(M1_TFT_CS, OUTPUT);  digitalWrite(M1_TFT_CS, HIGH);
    pinMode(M1_TFT_DC, OUTPUT);  digitalWrite(M1_TFT_DC, HIGH);
    pinMode(M1_TFT_RST, OUTPUT); digitalWrite(M1_TFT_RST, HIGH);

    SPI.end();
    delay(10);
    SPI.begin(M1_TFT_SCLK, M1_TFT_MISO, M1_TFT_MOSI, -1);

    digitalWrite(M1_TFT_RST, HIGH); delay(20);
    digitalWrite(M1_TFT_RST, LOW);  delay(25);
    digitalWrite(M1_TFT_RST, HIGH); delay(120);

    gTft.begin(M1_TFT_SPI_HZ);
    SPI.begin(M1_TFT_SCLK, M1_TFT_MISO, M1_TFT_MOSI, -1);
    applySanityRegs();
    delay(50);

    gTft.setRotation(0);
    gRot = 0;
    applyMadctl();
    syncWindow();
    gTft.fillScreen(C_BLACK);

    gRot = 1; // Portrait 240x320
    gTft.setRotation(gRot);
    gTft.invertDisplay(gInvert);
    applyMadctl();
    syncWindow();
    gTft.fillScreen(C_BLACK);
    computeGeometry();

    Serial.printf("[TFT] ILI9341 initialized (%dx%d, Portrait)\n", gTft.width(), gTft.height());
}

void m1DisplaySetRotation(uint8_t rot) {
    gRot = rot & 0x03;
    gTft.setRotation(gRot);
    applyMadctl();
    syncWindow();
    gTft.fillScreen(C_BLACK);
    computeGeometry();
    gDrawnState = (Mark1State)255;
}

void m1DisplayToggleBgr() {
    gBgr = !gBgr;
    applyMadctl();
}

void m1DisplayToggleInvert() {
    gInvert = !gInvert;
    gTft.invertDisplay(gInvert);
}

Mark1State m1GetRobotState() { return gState; }

const char* m1StateToStr(Mark1State st) {
    switch (st) {
        case MARK1_ALONE:       return "ALONE";
        case MARK1_HAPPY:       return "HAPPY";
        case MARK1_PROCESSING:  return "PROCESSING";
        case MARK1_SPEAKING:    return "SPEAKING";
        case MARK1_AUDIO_ERROR: return "AUDIO_ERROR";
        default:                return "UNKNOWN";
    }
}

void m1SmileySetState(Mark1State st, const char* speechText) {
    gState = st;
    if (speechText) {
        snprintf(gSpeechBuf, sizeof(gSpeechBuf), "%s", speechText);
        gSpeechPage = 0;
        gLastPageMs = millis();
        if (st == MARK1_SPEAKING) {
            gDrawnState = (Mark1State)255; // Force text refresh
        }
    }
}

void m1SmileySetMouthLevel(uint8_t level0to4) {
    if (level0to4 > 4) level0to4 = 4;
    gMouthLevel = level0to4;
    if (gState == MARK1_SPEAKING && gMouthLevel != gDrawnMouthLevel) {
        drawMouth(MARK1_SPEAKING, gMouthLevel);
    }
}

void m1SmileyTick(bool wifiConnected, bool sensorReady) {
    uint32_t now = millis();

    if (gState != gDrawnState) {
        gDrawnState = gState;
        drawHeadBase(gState);
        drawEyes(gState, false);
        drawMouth(gState, (gState == MARK1_SPEAKING) ? gMouthLevel : 0);

        switch (gState) {
            case MARK1_ALONE:
                renderCaptionArea("estou sozinho", C_WHITE, 2);
                break;
            case MARK1_HAPPY:
                renderCaptionArea("OIeeee", C_MINT, 3);
                break;
            case MARK1_PROCESSING:
                renderCaptionArea("Pensando...", C_WARN, 2);
                break;
            case MARK1_SPEAKING:
                renderCaptionArea(gSpeechBuf, C_WHITE, 2);
                break;
            case MARK1_AUDIO_ERROR:
                renderCaptionArea(gSpeechBuf[0] ? gSpeechBuf : "Erro de audio", C_ERR, 2);
                break;
        }
    }

    // Subtle status dots in top corners (Wi-Fi left, ToF right)
    gTft.fillCircle(10, 10, 3, wifiConnected ? C_CYAN : C_WARN);
    gTft.fillCircle(gTft.width() - 10, 10, 3, sensorReady ? C_MINT : C_WARN);

    // Gentle blinking
    if (gM1Cfg.animEyes) {
        if (!gBlinkClosed && (now - gLastBlinkMs >= 3500)) {
            gBlinkClosed = true;
            gBlinkEndMs  = now + 130;
            drawEyes(gState, true);
        } else if (gBlinkClosed && now >= gBlinkEndMs) {
            gBlinkClosed = false;
            gLastBlinkMs = now;
            drawEyes(gState, false);
        }
    }

    // Auto-paginate long spoken text every 2.8 s
    if (gState == MARK1_SPEAKING && strlen(gSpeechBuf) > 54 && (now - gLastPageMs >= 2800)) {
        gLastPageMs = now;
        gSpeechPage++;
        renderCaptionArea(gSpeechBuf, C_WHITE, 2);
    }
}

#endif // FIRMWARE_MODE_MARK1_VOICE
