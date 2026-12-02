#include "camera_manager.h"
#include "camera_config.h"
#include "firmware_config.h"

CameraInfo gCamInfo = {
    false,
    0,
    0,
    0,
    0,
    "Not Detected",
    "Not initialized",
    PIXFORMAT_RGB565,
    FRAMESIZE_QVGA,
    CAM_XCLK_FREQ_HZ,
    1
};

const char* identifySensorModel(uint16_t pid) {
    switch (pid) {
        case OV5640_PID: return "OV5640 (5MP)";
        case OV2640_PID: return "OV2640 (2MP)";
        case OV3660_PID: return "OV3660 (3MP)";
        case OV7725_PID: return "OV7725 (VGA)";
        case OV7670_PID: return "OV7670 (VGA)";
        case GC2145_PID: return "GC2145 (2MP)";
        case GC032A_PID: return "GC032A";
        case GC0308_PID: return "GC0308";
        case NT99141_PID: return "NT99141";
        default:         return "Unknown Sensor";
    }
}

void printCameraPinMapping() {
    Serial.println("---------- ESP32-S3-CAM FPC INTERNAL PIN MAPPING -----------");
    Serial.printf("[CAM] XCLK=GPIO%d | PCLK=GPIO%d | VSYNC=GPIO%d | HREF=GPIO%d\n",
                  CAM_PIN_XCLK, CAM_PIN_PCLK, CAM_PIN_VSYNC, CAM_PIN_HREF);
    Serial.printf("[CAM] SCCB SDA(SIOD)=GPIO%d | SCL(SIOC)=GPIO%d\n",
                  CAM_PIN_SIOD, CAM_PIN_SIOC);
    Serial.printf("[CAM] D0(Y2)=%d D1(Y3)=%d D2(Y4)=%d D3(Y5)=%d\n",
                  CAM_PIN_Y2, CAM_PIN_Y3, CAM_PIN_Y4, CAM_PIN_Y5);
    Serial.printf("[CAM] D4(Y6)=%d D5(Y7)=%d D6(Y8)=%d D7(Y9)=%d\n",
                  CAM_PIN_Y6, CAM_PIN_Y7, CAM_PIN_Y8, CAM_PIN_Y9);
    Serial.printf("[CAM] PWDN=%d | RESET=%d (hardware managed on FPC)\n",
                  CAM_PIN_PWDN, CAM_PIN_RESET);
    Serial.println("------------------------------------------------------------");
}

void deinitOv5640Camera() {
    if (gCamInfo.initialized) {
        esp_camera_deinit();
        gCamInfo.initialized = false;
    }
}

bool initOv5640Camera(pixformat_t format, framesize_t frameSize, uint8_t fbCount, uint32_t xclkHz) {
    deinitOv5640Camera();

    gCamInfo.pixelFormat = format;
    gCamInfo.frameSize   = frameSize;
    gCamInfo.xclkHz      = xclkHz;
    gCamInfo.fbCount     = fbCount;
    gCamInfo.pid         = 0;
    snprintf(gCamInfo.modelName, sizeof(gCamInfo.modelName), "Not Detected");
    snprintf(gCamInfo.lastError, sizeof(gCamInfo.lastError), "Initializing...");

    bool hasPsram = psramFound() && (ESP.getPsramSize() > 0);
    Serial.printf("[CAM] PSRAM check: %s (%lu MB)\n",
                  hasPsram ? "AVAILABLE" : "UNAVAILABLE",
                  (unsigned long)(ESP.getPsramSize() / (1024UL * 1024UL)));

    if (!hasPsram) {
        Serial.println("[WARN] PSRAM not detected! Framebuffers will fall back to DRAM (limited).");
    }

    camera_config_t config = {};
    config.ledc_channel = LEDC_CHANNEL_0;
    config.ledc_timer   = LEDC_TIMER_0;
    config.pin_d0       = CAM_PIN_Y2;
    config.pin_d1       = CAM_PIN_Y3;
    config.pin_d2       = CAM_PIN_Y4;
    config.pin_d3       = CAM_PIN_Y5;
    config.pin_d4       = CAM_PIN_Y6;
    config.pin_d5       = CAM_PIN_Y7;
    config.pin_d6       = CAM_PIN_Y8;
    config.pin_d7       = CAM_PIN_Y9;
    config.pin_xclk     = CAM_PIN_XCLK;
    config.pin_pclk     = CAM_PIN_PCLK;
    config.pin_vsync    = CAM_PIN_VSYNC;
    config.pin_href     = CAM_PIN_HREF;
    config.pin_sccb_sda = CAM_PIN_SIOD;
    config.pin_sccb_scl = CAM_PIN_SIOC;
    config.pin_pwdn     = CAM_PIN_PWDN;
    config.pin_reset    = CAM_PIN_RESET;
    config.xclk_freq_hz = (int)xclkHz;
    config.pixel_format = format;
    config.frame_size   = frameSize;
    config.jpeg_quality = 12;
    config.fb_count     = hasPsram ? fbCount : 1;
    config.fb_location  = hasPsram ? CAMERA_FB_IN_PSRAM : CAMERA_FB_IN_DRAM;
    config.grab_mode    = (fbCount > 1) ? CAMERA_GRAB_LATEST : CAMERA_GRAB_WHEN_EMPTY;

    Serial.printf("[CAM] Calling esp_camera_init() @ XCLK=%lu MHz, fmt=%s, fb=%u (%s)...\n",
                  (unsigned long)(xclkHz / 1000000UL),
                  (format == PIXFORMAT_RGB565) ? "RGB565" : "JPEG",
                  config.fb_count,
                  hasPsram ? "PSRAM" : "DRAM");

    esp_err_t err = esp_camera_init(&config);
    if (err != ESP_OK) {
        gCamInfo.initialized = false;
        if (err == ESP_ERR_NOT_FOUND) {
            snprintf(gCamInfo.lastError, sizeof(gCamInfo.lastError),
                     "Sensor not found / SCCB fail (0x%x). Check FPC cable & GPIO9-13.", (unsigned)err);
        } else if (err == ESP_ERR_NO_MEM) {
            snprintf(gCamInfo.lastError, sizeof(gCamInfo.lastError),
                     "Out of memory / PSRAM alloc failed (0x%x).", (unsigned)err);
        } else {
            snprintf(gCamInfo.lastError, sizeof(gCamInfo.lastError),
                     "esp_camera_init failed: 0x%x (%s)", (unsigned)err, esp_err_to_name(err));
        }
        Serial.printf("[ERR] %s\n", gCamInfo.lastError);
        return false;
    }

    sensor_t* s = esp_camera_sensor_get();
    if (!s) {
        snprintf(gCamInfo.lastError, sizeof(gCamInfo.lastError), "esp_camera_sensor_get() returned NULL");
        Serial.printf("[ERR] %s\n", gCamInfo.lastError);
        esp_camera_deinit();
        return false;
    }

    gCamInfo.initialized = true;
    gCamInfo.pid  = s->id.PID;
    gCamInfo.ver  = s->id.VER;
    gCamInfo.midl = s->id.MIDL;
    gCamInfo.midh = s->id.MIDH;
    snprintf(gCamInfo.modelName, sizeof(gCamInfo.modelName), "%s", identifySensorModel(gCamInfo.pid));
    snprintf(gCamInfo.lastError, sizeof(gCamInfo.lastError), "OK");

    Serial.printf("[CAM] Sensor CONFIRMED via SCCB: %s | PID=0x%04X VER=0x%02X MID=0x%02X%02X\n",
                  gCamInfo.modelName, gCamInfo.pid, gCamInfo.ver, gCamInfo.midh, gCamInfo.midl);

    if (gCamInfo.pid != OV5640_PID) {
        Serial.printf("[WARN] Expected OV5640 (PID 0x%04X), detected 0x%04X (%s).\n",
                      (unsigned)OV5640_PID, (unsigned)gCamInfo.pid, gCamInfo.modelName);
    }

    // Apply balanced defaults for OV5640
    s->set_brightness(s, 0);
    s->set_contrast(s, 0);
    s->set_saturation(s, 0);
    s->set_whitebal(s, 1);
    s->set_awb_gain(s, 1);
    s->set_exposure_ctrl(s, 1);
    s->set_aec2(s, 1);
    s->set_gain_ctrl(s, 1);
    s->set_vflip(s, 0);
    s->set_hmirror(s, 0);

    return true;
}

FrameValidation validateCapturedFrame(const camera_fb_t* fb, uint32_t captureMs) {
    FrameValidation v = {};
    v.captureMs = captureMs;

    if (!fb || !fb->buf || fb->len == 0) {
        v.corruptSize = true;
        return v;
    }

    v.byteLength = fb->len;

    if (fb->format == PIXFORMAT_RGB565) {
        size_t expected = (size_t)fb->width * (size_t)fb->height * 2;
        if (fb->len != expected) {
            v.corruptSize = true;
        }
        const uint16_t* px = reinterpret_cast<const uint16_t*>(fb->buf);
        size_t totalPx = fb->len / 2;
        size_t step = (totalPx > 256) ? (totalPx / 256) : 1;

        uint16_t minV = 0xFFFF;
        uint16_t maxV = 0x0000;
        uint16_t prev = px[0];
        uint32_t transitions = 0;

        for (size_t i = 0; i < totalPx; i += step) {
            uint16_t c = px[i];
            if (c < minV) minV = c;
            if (c > maxV) maxV = c;
            if (c != prev) {
                transitions++;
                prev = c;
            }
        }

        v.sampleMin = minV;
        v.sampleMax = maxV;
        v.uniqueSamples = transitions;
        v.allBlack = (maxV == 0x0000);
        v.allWhite = (minV == 0xFFFF);
        v.valid    = (!v.corruptSize && !v.allBlack && !v.allWhite);
    } else if (fb->format == PIXFORMAT_JPEG) {
        bool soiOk = (fb->len >= 4 && fb->buf[0] == 0xFF && fb->buf[1] == 0xD8);
        bool eoiOk = (fb->len >= 4 && fb->buf[fb->len - 2] == 0xFF && fb->buf[fb->len - 1] == 0xD9);
        v.corruptSize = !(soiOk && eoiOk);
        v.valid = !v.corruptSize;
    } else {
        v.valid = (fb->len > 0);
    }

    return v;
}

void printCameraStatus() {
    Serial.println("===================== CAMERA STATUS ========================");
    Serial.printf("[CHIP]  %s | CPU=%lu MHz | Flash=%lu MB | PSRAM=%lu MB (free %lu KB)\n",
                  ESP.getChipModel(),
                  (unsigned long)ESP.getCpuFreqMHz(),
                  (unsigned long)(ESP.getFlashChipSize() / (1024UL * 1024UL)),
                  (unsigned long)(ESP.getPsramSize() / (1024UL * 1024UL)),
                  (unsigned long)(ESP.getFreePsram() / 1024UL));
    Serial.printf("[HEAP]  %lu / %lu bytes free\n",
                  (unsigned long)ESP.getFreeHeap(),
                  (unsigned long)ESP.getHeapSize());
    Serial.printf("[CAM]   Init=%s | Model=%s | PID=0x%04X | XCLK=%lu MHz\n",
                  gCamInfo.initialized ? "OK" : "FAILED",
                  gCamInfo.modelName,
                  (unsigned)gCamInfo.pid,
                  (unsigned long)(gCamInfo.xclkHz / 1000000UL));
    Serial.printf("[CAM]   Status: %s\n", gCamInfo.lastError);
    Serial.println("============================================================");
}

bool setCamHMirror(bool enable) {
    sensor_t* s = esp_camera_sensor_get();
    if (!s) return false;
    return s->set_hmirror(s, enable ? 1 : 0) == 0;
}

bool setCamVFlip(bool enable) {
    sensor_t* s = esp_camera_sensor_get();
    if (!s) return false;
    return s->set_vflip(s, enable ? 1 : 0) == 0;
}

bool setCamBrightness(int level) {
    sensor_t* s = esp_camera_sensor_get();
    if (!s) return false;
    if (level < -2) level = -2;
    if (level > 2)  level = 2;
    return s->set_brightness(s, level) == 0;
}

bool setCamContrast(int level) {
    sensor_t* s = esp_camera_sensor_get();
    if (!s) return false;
    if (level < -2) level = -2;
    if (level > 2)  level = 2;
    return s->set_contrast(s, level) == 0;
}

bool setCamSaturation(int level) {
    sensor_t* s = esp_camera_sensor_get();
    if (!s) return false;
    if (level < -2) level = -2;
    if (level > 2)  level = 2;
    return s->set_saturation(s, level) == 0;
}

bool setCamAutoExposure(bool enable) {
    sensor_t* s = esp_camera_sensor_get();
    if (!s) return false;
    return s->set_exposure_ctrl(s, enable ? 1 : 0) == 0;
}

bool setCamAutoWhiteBalance(bool enable) {
    sensor_t* s = esp_camera_sensor_get();
    if (!s) return false;
    return s->set_whitebal(s, enable ? 1 : 0) == 0;
}

bool triggerOv5640AutofocusProbe() {
    sensor_t* s = esp_camera_sensor_get();
    if (!s || gCamInfo.pid != OV5640_PID) {
        Serial.println("[AF] Autofocus requires an initialized OV5640 sensor with AF VCM lens.");
        return false;
    }
    // Check OV5640 AF firmware status register (0x3029): 0x00/0xFF indicates no AF MCU firmware loaded
    int afStatus = s->get_reg(s, 0x3029, 0xFF);
    Serial.printf("[AF] OV5640 reg 0x3029 status = 0x%02X\n", afStatus & 0xFF);
    if (afStatus <= 0 || afStatus == 0xFF) {
        Serial.println("[AF] AF firmware not active on this lens/module (fixed-focus or AF firmware not loaded).");
        return false;
    }
    // Issue single autofocus trigger (0x3022 = 0x03)
    int rc = s->set_reg(s, 0x3022, 0xFF, 0x03);
    Serial.printf("[AF] Single autofocus trigger sent (rc=%d)\n", rc);
    return rc == 0;
}
