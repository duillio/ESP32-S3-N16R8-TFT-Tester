#if defined(FIRMWARE_MODE_CAMERA_TFT) && FIRMWARE_MODE_CAMERA_TFT

#include <Arduino.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ILI9341.h>
#include "hardware_config.h"
#include "firmware_config.h"
#include "camera_config.h"
#include "camera_manager.h"

// Dedicated FSPI bus on conflict-free GPIOs (CS=21, DC=47, RST=14, MOSI=41, SCLK=42, MISO=1)
static Adafruit_ILI9341 gCamTft(&SPI, CAM_TFT_DC, CAM_TFT_CS, CAM_TFT_RST);

static constexpr uint16_t L_BG     = 0x0841;
static constexpr uint16_t L_CARD   = 0x10A3;
static constexpr uint16_t L_ACCENT = 0x05FF;
static constexpr uint16_t L_WHITE  = 0xFFFF;
static constexpr uint16_t L_BLACK  = 0x0000;
static constexpr uint16_t L_RED    = 0xF800;
static constexpr uint16_t L_GREEN  = 0x2E8B;
static constexpr uint16_t L_YELLOW = 0xFFE0;
static constexpr uint16_t L_MUTED  = 0x8410;

// Live View runtime settings
static bool     gShowHud       = true;
static bool     gShowCrosshair = false;
static bool     gSwapBytes     = true;   // OV5640 RGB565 is big-endian; toggle with 'swap'
static bool     gTftInvert     = false;
static bool     gTftBgr        = true;
static uint8_t  gTftRot        = 1;      // Landscape 320x240
static uint32_t gTftSpiHz      = CAM_TFT_SPI_FREQ;
static bool     gCamHMirror    = false;
static bool     gCamVFlip      = false;
static int      gCamBright     = 0;
static int      gCamContrast   = 0;
static int      gCamSat        = 0;

static float    gMeasuredFps   = 0.0f;
static uint32_t gFpsFrames     = 0;
static uint32_t gFpsWindowMs   = 0;
static uint32_t gLastLogMs     = 0;
static uint32_t gConsecErrors  = 0;
static String   gLiveCmdBuf;

static void applyTftMadctl() {
    uint8_t madctl = (gTftRot == 3) ? 0xE0 : 0x20;
    if (gTftBgr) madctl |= 0x08;
    gCamTft.sendCommand(0x36, &madctl, 1);
}

static void initConflictFreeTft() {
    pinMode(CAM_TFT_CS, OUTPUT);
    digitalWrite(CAM_TFT_CS, HIGH);
    pinMode(CAM_TFT_DC, OUTPUT);
    digitalWrite(CAM_TFT_DC, HIGH);
    pinMode(CAM_TFT_RST, OUTPUT);
    digitalWrite(CAM_TFT_RST, HIGH);
    delay(15);
    digitalWrite(CAM_TFT_RST, LOW);
    delay(30);
    digitalWrite(CAM_TFT_RST, HIGH);
    delay(120);

    SPI.end();
    delay(10);
    // Bind SPI exclusively to conflict-free right-side GPIOs (ss=-1 for manual CS)
    SPI.begin(CAM_TFT_SCLK, CAM_TFT_MISO, CAM_TFT_MOSI, -1);

    gCamTft.begin(gTftSpiHz);
    gCamTft.setRotation(gTftRot);
    gCamTft.invertDisplay(gTftInvert);
    if (!gTftBgr) applyTftMadctl();

    Serial.printf("[TFT] Conflict-free SPI initialized @ %lu MHz (CS=%d DC=%d RST=%d MOSI=%d SCLK=%d MISO=%d)\n",
                  (unsigned long)(gTftSpiHz / 1000000UL),
                  CAM_TFT_CS, CAM_TFT_DC, CAM_TFT_RST,
                  CAM_TFT_MOSI, CAM_TFT_SCLK, CAM_TFT_MISO);
}

static void drawSplashStep(int stepIndex, const char* msg, uint16_t color) {
    int16_t y = 58 + stepIndex * 24;
    gCamTft.fillRect(14, y, 292, 20, L_BG);
    gCamTft.setTextSize(1);
    gCamTft.setTextColor(color, L_BG);
    gCamTft.setCursor(18, y + 6);
    gCamTft.print(msg);
}

static void drawSplashHeader() {
    gCamTft.fillScreen(L_BG);
    gCamTft.drawRect(4, 4, 312, 232, L_ACCENT);
    gCamTft.fillRect(6, 6, 308, 36, L_CARD);
    gCamTft.drawFastHLine(6, 42, 308, L_ACCENT);
    gCamTft.setTextSize(2);
    gCamTft.setTextColor(L_ACCENT, L_CARD);
    gCamTft.setCursor(22, 16);
    gCamTft.print("ESP32-S3 CAMERA SYSTEM");
}

static void drawErrorScreen(const char* title, const char* detail) {
    gCamTft.fillScreen(L_BG);
    gCamTft.drawRect(4, 4, 312, 232, L_RED);
    gCamTft.fillRect(6, 6, 308, 32, 0x6000);
    gCamTft.setTextSize(2);
    gCamTft.setTextColor(L_WHITE, 0x6000);
    gCamTft.setCursor(16, 14);
    gCamTft.print(title);

    gCamTft.setTextSize(1);
    gCamTft.setTextColor(L_YELLOW, L_BG);
    gCamTft.setTextWrap(true);
    gCamTft.setCursor(14, 52);
    gCamTft.print(detail);

    gCamTft.setTextColor(L_WHITE, L_BG);
    gCamTft.setCursor(14, 108);
    gCamTft.print("Verifique:");
    gCamTft.setCursor(14, 124);
    gCamTft.print("1. Cabo flat FPC da OV5640 bem encaixado");
    gCamTft.setCursor(14, 140);
    gCamTft.print("2. Nenhum jumper do TFT nos GPIOs 9..13");
    gCamTft.setCursor(14, 156);
    gCamTft.print("3. TFT ligado nos GPIOs livres:");
    gCamTft.setTextColor(L_ACCENT, L_BG);
    gCamTft.setCursor(14, 172);
    gCamTft.print("   CS=21 DC=47 RST=14 MOSI=41 SCK=42");
    gCamTft.setTextColor(L_MUTED, L_BG);
    gCamTft.setCursor(14, 206);
    gCamTft.print("Envie 'reset' ou 'info' no Monitor Serial");
}

static void drawLiveHudOverlay() {
    // Top translucent-style dark strip
    gCamTft.fillRect(0, 0, 320, 18, L_BLACK);

    // Pulsing LIVE indicator
    bool pulse = ((millis() / 500) & 1) == 0;
    gCamTft.fillCircle(9, 9, 4, pulse ? L_RED : 0x7800);
    gCamTft.setTextSize(1);
    gCamTft.setTextColor(L_WHITE, L_BLACK);
    gCamTft.setCursor(18, 5);
    gCamTft.print("LIVE");

    // Sensor model
    gCamTft.setTextColor(L_ACCENT, L_BLACK);
    gCamTft.setCursor(54, 5);
    gCamTft.print(gCamInfo.modelName);

    // Resolution & FPS
    gCamTft.setTextColor(L_GREEN, L_BLACK);
    gCamTft.setCursor(182, 5);
    gCamTft.printf("320x240 %.1f FPS", gMeasuredFps);

    // Working heartbeat indicator on far right
    gCamTft.fillRect(306, 5, 8, 8, pulse ? L_GREEN : L_CARD);

    // Optional center crosshair
    if (gShowCrosshair) {
        int16_t cx = 160;
        int16_t cy = 120;
        gCamTft.drawFastHLine(cx - 14, cy, 29, L_ACCENT);
        gCamTft.drawFastVLine(cx, cy - 14, 29, L_ACCENT);
        gCamTft.drawCircle(cx, cy, 10, L_YELLOW);
    }
}

static void printLiveHelp() {
    Serial.println("============= OV5640 TFT LIVE VIEW COMMANDS ================");
    Serial.println("  help          - Show this command list");
    Serial.println("  info          - Show hardware, camera PID & FPS status");
    Serial.println("  pins          - Show FPC camera + conflict-free TFT pins");
    Serial.println("  hud           - Toggle LIVE HUD overlay ON/OFF");
    Serial.println("  crosshair     - Toggle center crosshair ON/OFF");
    Serial.println("  hmirror       - Toggle horizontal mirror");
    Serial.println("  vflip         - Toggle vertical flip");
    Serial.println("  swap          - Toggle RGB565 byte order (big/little endian)");
    Serial.println("  bgr           - Toggle TFT RGB/BGR color order");
    Serial.println("  invert        - Toggle TFT color inversion");
    Serial.println("  rotate        - Flip landscape 90 <-> 270 deg");
    Serial.println("  brightness N  - Set brightness (-2 to 2)");
    Serial.println("  contrast N    - Set contrast (-2 to 2)");
    Serial.println("  saturation N  - Set saturation (-2 to 2)");
    Serial.println("  aec 0|1       - Auto exposure OFF/ON");
    Serial.println("  awb 0|1       - Auto white balance OFF/ON");
    Serial.println("  af            - Probe OV5640 autofocus");
    Serial.println("  spi 10|20|40  - Set TFT SPI frequency in MHz");
    Serial.println("  reset         - Re-initialize camera and TFT");
    Serial.println("============================================================");
}

static void startCameraSequenceWithSplash() {
    drawSplashHeader();
    drawSplashStep(0, "> Inicializando camera OV5640...", L_WHITE);
    delay(200);

    bool hasPsram = psramFound() && (ESP.getPsramSize() > 0);
    char psramLine[48];
    snprintf(psramLine, sizeof(psramLine), "> Verificando PSRAM... %lu MB %s",
             (unsigned long)(ESP.getPsramSize() / (1024UL * 1024UL)),
             hasPsram ? "OK" : "AUSENTE");
    drawSplashStep(1, psramLine, hasPsram ? L_GREEN : L_YELLOW);
    delay(200);

    drawSplashStep(2, "> Identificando sensor via SCCB...", L_WHITE);
    // Use 1 framebuffer in PSRAM initially as specified for stability
    bool ok = initOv5640Camera(PIXFORMAT_RGB565, FRAMESIZE_QVGA, 1, CAM_XCLK_FREQ_HZ);
    if (!ok) {
        drawSplashStep(2, "> ERRO: Sensor nao encontrado (SCCB)", L_RED);
        delay(800);
        drawErrorScreen("CAMERA ERRO", gCamInfo.lastError);
        return;
    }

    char sensorLine[48];
    snprintf(sensorLine, sizeof(sensorLine), "> Sensor: %s (PID 0x%04X)",
             gCamInfo.modelName, (unsigned)gCamInfo.pid);
    drawSplashStep(2, sensorLine, L_GREEN);
    delay(250);

    drawSplashStep(3, "> Capturando imagem de teste...", L_WHITE);
    uint32_t t0 = millis();
    camera_fb_t* fb = esp_camera_fb_get();
    uint32_t capMs = millis() - t0;
    if (!fb) {
        drawSplashStep(3, "> ERRO: Falha ao capturar framebuffer", L_RED);
        delay(800);
        drawErrorScreen("CAPTURA ERRO", "esp_camera_fb_get() retornou NULL");
        return;
    }
    FrameValidation fv = validateCapturedFrame(fb, capMs);
    esp_camera_fb_return(fb);

    if (fv.corruptSize) {
        drawSplashStep(3, "> AVISO: Tamanho de frame inconsistente", L_YELLOW);
    } else if (fv.allBlack) {
        drawSplashStep(3, "> AVISO: Frame inicial preto (verifique lente)", L_YELLOW);
    } else if (fv.allWhite) {
        drawSplashStep(3, "> AVISO: Frame inicial branco (verifique FPC)", L_YELLOW);
    } else {
        drawSplashStep(3, "> Framebuffer validado com sucesso!", L_GREEN);
    }
    delay(250);

    drawSplashStep(4, "> Iniciando visualizacao ao vivo...", L_ACCENT);
    delay(350);
    gFpsWindowMs = millis();
    gFpsFrames = 0;
}

static void handleLiveCommand(String cmd) {
    cmd.trim();
    cmd.toLowerCase();
    if (cmd.length() == 0) return;

    Serial.printf("[CMD] > %s\n", cmd.c_str());

    if (cmd == "help" || cmd == "?") {
        printLiveHelp();
    } else if (cmd == "info") {
        printCameraStatus();
        Serial.printf("[LIVE] FPS=%.1f | HUD=%s | Crosshair=%s | SwapBytes=%s | BGR=%s | Inv=%s | SPI=%lu MHz\n",
                      gMeasuredFps, gShowHud ? "ON" : "OFF", gShowCrosshair ? "ON" : "OFF",
                      gSwapBytes ? "BIG" : "LITTLE", gTftBgr ? "BGR" : "RGB",
                      gTftInvert ? "ON" : "OFF", (unsigned long)(gTftSpiHz / 1000000UL));
    } else if (cmd == "pins") {
        printCameraPinMapping();
        Serial.printf("[TFT] Conflict-free pins: CS=%d DC=%d RST=%d MOSI=%d SCLK=%d MISO=%d\n",
                      CAM_TFT_CS, CAM_TFT_DC, CAM_TFT_RST, CAM_TFT_MOSI, CAM_TFT_SCLK, CAM_TFT_MISO);
    } else if (cmd == "hud") {
        gShowHud = !gShowHud;
        Serial.printf("[LIVE] HUD overlay: %s\n", gShowHud ? "ON" : "OFF");
    } else if (cmd == "crosshair") {
        gShowCrosshair = !gShowCrosshair;
        Serial.printf("[LIVE] Center crosshair: %s\n", gShowCrosshair ? "ON" : "OFF");
    } else if (cmd == "hmirror") {
        gCamHMirror = !gCamHMirror;
        setCamHMirror(gCamHMirror);
        Serial.printf("[CAM] H-Mirror: %s\n", gCamHMirror ? "ON" : "OFF");
    } else if (cmd == "vflip") {
        gCamVFlip = !gCamVFlip;
        setCamVFlip(gCamVFlip);
        Serial.printf("[CAM] V-Flip: %s\n", gCamVFlip ? "ON" : "OFF");
    } else if (cmd == "swap") {
        gSwapBytes = !gSwapBytes;
        Serial.printf("[LIVE] RGB565 bigEndian push: %s\n", gSwapBytes ? "TRUE" : "FALSE");
    } else if (cmd == "bgr") {
        gTftBgr = !gTftBgr;
        applyTftMadctl();
        Serial.printf("[TFT] Color order: %s\n", gTftBgr ? "BGR" : "RGB");
    } else if (cmd == "invert") {
        gTftInvert = !gTftInvert;
        gCamTft.invertDisplay(gTftInvert);
        Serial.printf("[TFT] Inversion: %s\n", gTftInvert ? "ON" : "OFF");
    } else if (cmd == "rotate") {
        gTftRot = (gTftRot == 1) ? 3 : 1;
        gCamTft.setRotation(gTftRot);
        if (!gTftBgr) applyTftMadctl();
        Serial.printf("[TFT] Rotation: %u deg\n", (unsigned)(gTftRot * 90));
    } else if (cmd.startsWith("brightness ")) {
        gCamBright = cmd.substring(11).toInt();
        setCamBrightness(gCamBright);
        Serial.printf("[CAM] Brightness: %d\n", gCamBright);
    } else if (cmd.startsWith("contrast ")) {
        gCamContrast = cmd.substring(9).toInt();
        setCamContrast(gCamContrast);
        Serial.printf("[CAM] Contrast: %d\n", gCamContrast);
    } else if (cmd.startsWith("saturation ")) {
        gCamSat = cmd.substring(11).toInt();
        setCamSaturation(gCamSat);
        Serial.printf("[CAM] Saturation: %d\n", gCamSat);
    } else if (cmd == "aec 0" || cmd == "aec 1") {
        bool on = cmd.endsWith("1");
        setCamAutoExposure(on);
        Serial.printf("[CAM] Auto Exposure: %s\n", on ? "ON" : "OFF");
    } else if (cmd == "awb 0" || cmd == "awb 1") {
        bool on = cmd.endsWith("1");
        setCamAutoWhiteBalance(on);
        Serial.printf("[CAM] Auto White Balance: %s\n", on ? "ON" : "OFF");
    } else if (cmd == "af") {
        triggerOv5640AutofocusProbe();
    } else if (cmd == "spi 10" || cmd == "spi 20" || cmd == "spi 40") {
        gTftSpiHz = (uint32_t)cmd.substring(4).toInt() * 1000000UL;
        gCamTft.setSPISpeed(gTftSpiHz);
        Serial.printf("[TFT] SPI speed updated to %lu MHz\n", (unsigned long)(gTftSpiHz / 1000000UL));
    } else if (cmd == "reset") {
        initConflictFreeTft();
        startCameraSequenceWithSplash();
    } else {
        Serial.printf("[ERR] Unknown command '%s'. Type 'help'.\n", cmd.c_str());
    }
}

void cameraTftLiveSetup() {
    Serial.begin(SERIAL_BAUD_RATE);
    uint32_t t0 = millis();
    while (!Serial && (millis() - t0 < 1500)) delay(10);

    Serial.println();
    Serial.println("============================================================");
    Serial.printf("[BOOT] %s v%s — %s\n", FIRMWARE_PROJECT_NAME, FIRMWARE_VERSION, PROFILE_NAME);
    Serial.println("[MODE] OV5640 + TFT Live View (Wi-Fi OFF, Conflict-Free GPIOs)");
    Serial.println("============================================================");

    initConflictFreeTft();
    printCameraPinMapping();
    startCameraSequenceWithSplash();
    printCameraStatus();
    printLiveHelp();
}

void cameraTftLiveLoop() {
    while (Serial.available() > 0) {
        char c = (char)Serial.read();
        if (c == '\r') continue;
        if (c == '\n') {
            handleLiveCommand(gLiveCmdBuf);
            gLiveCmdBuf = "";
        } else if (gLiveCmdBuf.length() < 64) {
            gLiveCmdBuf += c;
        }
    }

    if (!gCamInfo.initialized) {
        delay(100);
        return;
    }

    uint32_t tCap0 = millis();
    camera_fb_t* fb = esp_camera_fb_get();
    uint32_t capMs = millis() - tCap0;

    if (!fb) {
        gConsecErrors++;
        if (gConsecErrors % 10 == 1) {
            Serial.printf("[ERR] Frame capture failed (%lu consecutive)\n", (unsigned long)gConsecErrors);
        }
        delay(20);
        return;
    }
    gConsecErrors = 0;

    uint32_t tRen0 = millis();
    if (fb->format == PIXFORMAT_RGB565 && fb->width == 320 && fb->height == 240) {
        // Fast DMA-backed fullscreen SPI pixel push
        gCamTft.startWrite();
        gCamTft.setAddrWindow(0, 0, 320, 240);
        gCamTft.writePixels(reinterpret_cast<uint16_t*>(fb->buf), 320UL * 240UL, true, gSwapBytes);
        gCamTft.endWrite();
    }
    uint32_t renMs = millis() - tRen0;

    esp_camera_fb_return(fb);

    if (gShowHud) {
        drawLiveHudOverlay();
    }

    gFpsFrames++;
    uint32_t elapsed = millis() - gFpsWindowMs;
    if (elapsed >= 1000) {
        gMeasuredFps = (gFpsFrames * 1000.0f) / (float)elapsed;
        gFpsFrames = 0;
        gFpsWindowMs = millis();
    }

    if (millis() - gLastLogMs >= 3000) {
        gLastLogMs = millis();
        Serial.printf("[LIVE] %s | 320x240 | cap=%lu ms | render=%lu ms | FPS=%.1f | heap=%lu KB | psram=%lu KB\n",
                      gCamInfo.modelName,
                      (unsigned long)capMs,
                      (unsigned long)renMs,
                      gMeasuredFps,
                      (unsigned long)(ESP.getFreeHeap() / 1024UL),
                      (unsigned long)(ESP.getFreePsram() / 1024UL));
    }
}

#endif // FIRMWARE_MODE_CAMERA_TFT
