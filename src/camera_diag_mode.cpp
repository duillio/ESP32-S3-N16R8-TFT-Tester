#if defined(FIRMWARE_MODE_CAMERA_DIAG) && FIRMWARE_MODE_CAMERA_DIAG

#include <Arduino.h>
#include "hardware_config.h"
#include "firmware_config.h"
#include "camera_config.h"
#include "camera_manager.h"

static String gCamDiagCmdBuf;
static uint32_t gDiagFrameCount = 0;
static uint32_t gDiagValidCount = 0;
static uint32_t gDiagErrorCount = 0;
static uint32_t gLastCaptureMs  = 0;
static bool gContinuousCapture  = true;

static void printDiagHelp() {
    Serial.println("========== OV5640 CAMERA DIAGNOSTIC COMMANDS ===============");
    Serial.println("  help          - Show this help");
    Serial.println("  info          - Show ESP32-S3, Flash, PSRAM & sensor status");
    Serial.println("  pins          - Show internal FPC camera pin mapping");
    Serial.println("  capture       - Capture & validate a single frame");
    Serial.println("  loop          - Toggle continuous capture ON/OFF");
    Serial.println("  format rgb565 - Re-init camera in QVGA RGB565");
    Serial.println("  format jpeg   - Re-init camera in QVGA JPEG");
    Serial.println("  xclk 10|16|20 - Re-init camera with XCLK in MHz");
    Serial.println("  af            - Probe OV5640 autofocus support");
    Serial.println("  reset         - Re-initialize camera sensor");
    Serial.println("============================================================");
}

static void runSingleCaptureDiag() {
    if (!gCamInfo.initialized) {
        Serial.printf("[ERR] Camera not initialized: %s\n", gCamInfo.lastError);
        return;
    }

    uint32_t t0 = millis();
    camera_fb_t* fb = esp_camera_fb_get();
    uint32_t capMs = millis() - t0;

    if (!fb) {
        gDiagErrorCount++;
        Serial.printf("[ERR] Frame capture failed (esp_camera_fb_get returned NULL, %lu ms)\n",
                      (unsigned long)capMs);
        return;
    }

    gDiagFrameCount++;
    FrameValidation fv = validateCapturedFrame(fb, capMs);
    float fps = (capMs > 0) ? (1000.0f / capMs) : 0.0f;

    if (fv.valid) {
        gDiagValidCount++;
        Serial.printf("[FRAME #%lu] OK | %ux%u | %s | %lu B | cap=%lu ms (~%.1f FPS) | min=0x%04X max=0x%04X var=%lu | heap=%lu KB psram=%lu KB\n",
                      (unsigned long)gDiagFrameCount,
                      (unsigned)fb->width, (unsigned)fb->height,
                      (fb->format == PIXFORMAT_RGB565) ? "RGB565" : "JPEG",
                      (unsigned long)fv.byteLength,
                      (unsigned long)fv.captureMs,
                      fps,
                      (unsigned)fv.sampleMin, (unsigned)fv.sampleMax,
                      (unsigned long)fv.uniqueSamples,
                      (unsigned long)(ESP.getFreeHeap() / 1024UL),
                      (unsigned long)(ESP.getFreePsram() / 1024UL));
    } else {
        gDiagErrorCount++;
        Serial.printf("[FRAME #%lu] WARN | %ux%u | %lu B | cap=%lu ms | allBlack=%d allWhite=%d corrupt=%d\n",
                      (unsigned long)gDiagFrameCount,
                      (unsigned)fb->width, (unsigned)fb->height,
                      (unsigned long)fv.byteLength,
                      (unsigned long)fv.captureMs,
                      fv.allBlack ? 1 : 0,
                      fv.allWhite ? 1 : 0,
                      fv.corruptSize ? 1 : 0);
    }

    esp_camera_fb_return(fb);
}

static void handleDiagCommand(String cmd) {
    cmd.trim();
    cmd.toLowerCase();
    if (cmd.length() == 0) return;

    Serial.printf("[CMD] > %s\n", cmd.c_str());

    if (cmd == "help" || cmd == "?") {
        printDiagHelp();
    } else if (cmd == "info") {
        printCameraStatus();
    } else if (cmd == "pins") {
        printCameraPinMapping();
    } else if (cmd == "capture") {
        runSingleCaptureDiag();
    } else if (cmd == "loop") {
        gContinuousCapture = !gContinuousCapture;
        Serial.printf("[DIAG] Continuous capture: %s\n", gContinuousCapture ? "ON" : "OFF");
    } else if (cmd == "format rgb565") {
        initOv5640Camera(PIXFORMAT_RGB565, FRAMESIZE_QVGA, 1, gCamInfo.xclkHz);
    } else if (cmd == "format jpeg") {
        initOv5640Camera(PIXFORMAT_JPEG, FRAMESIZE_QVGA, 1, gCamInfo.xclkHz);
    } else if (cmd == "xclk 10") {
        initOv5640Camera(gCamInfo.pixelFormat, gCamInfo.frameSize, 1, 10000000);
    } else if (cmd == "xclk 16") {
        initOv5640Camera(gCamInfo.pixelFormat, gCamInfo.frameSize, 1, 16000000);
    } else if (cmd == "xclk 20") {
        initOv5640Camera(gCamInfo.pixelFormat, gCamInfo.frameSize, 1, 20000000);
    } else if (cmd == "af") {
        triggerOv5640AutofocusProbe();
    } else if (cmd == "reset") {
        initOv5640Camera(gCamInfo.pixelFormat, gCamInfo.frameSize, 1, gCamInfo.xclkHz);
    } else {
        Serial.printf("[ERR] Unknown command '%s'. Type 'help'.\n", cmd.c_str());
    }
}

void cameraDiagSetup() {
    Serial.begin(SERIAL_BAUD_RATE);
    uint32_t t0 = millis();
    while (!Serial && (millis() - t0 < 2000)) delay(10);

    Serial.println();
    Serial.println("============================================================");
    Serial.printf("[BOOT] %s v%s — %s\n", FIRMWARE_PROJECT_NAME, FIRMWARE_VERSION, PROFILE_NAME);
    Serial.println("[MODE] Exclusive Camera Diagnostic (TFT NOT initialized)");
    Serial.println("[WARN] Disconnect TFT jumpers from GPIO9..GPIO13 to avoid FPC bus contention!");
    Serial.println("============================================================");

    printCameraPinMapping();
    initOv5640Camera(PIXFORMAT_RGB565, FRAMESIZE_QVGA, 1, CAM_XCLK_FREQ_HZ);
    printCameraStatus();
    printDiagHelp();
}

void cameraDiagLoop() {
    while (Serial.available() > 0) {
        char c = (char)Serial.read();
        if (c == '\r') continue;
        if (c == '\n') {
            handleDiagCommand(gCamDiagCmdBuf);
            gCamDiagCmdBuf = "";
        } else if (gCamDiagCmdBuf.length() < 64) {
            gCamDiagCmdBuf += c;
        }
    }

    if (gContinuousCapture && (millis() - gLastCaptureMs >= 1500)) {
        gLastCaptureMs = millis();
        runSingleCaptureDiag();
    }
    delay(10);
}

#endif // FIRMWARE_MODE_CAMERA_DIAG
