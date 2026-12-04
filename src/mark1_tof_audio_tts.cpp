#if defined(FIRMWARE_MODE_MARK1_VOICE) && FIRMWARE_MODE_MARK1_VOICE

#include "mark1_modules.h"
#include <Wire.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <ESP_I2S.h>
#include <VL53L0X.h>
#include <VL53L1X.h>
#include <math.h>

// ============================================================================
// 1. ToFSensorManager (VL53L0X / VL53L1X Autodetect + Hysteresis + Auto-Greet)
// ============================================================================
Mark1SensorSnapshot gM1Sensor = {
    false, false, false, false, 0, 0.0f, 200.0f, "BUSCANDO"
};

static VL53L0X  gL0x;
static VL53L1X  gL1x;
static uint8_t  gSensorType      = 0; // 0=none, 1=L0X, 2=L1X
static float    gMedBuf[5]       = {0};
static size_t   gMedCount        = 0;
static size_t   gMedPos          = 0;
static uint8_t  gConsecNear      = 0;
static uint8_t  gConsecFar       = 0;
static uint8_t  gConsecErr       = 0;
static uint32_t gLastMeasureMs   = 0;
static uint32_t gLastReconnectMs = 0;
static uint32_t gFarSinceMs      = 0;
static bool     gGreetArmed      = true;
static bool     gGreetPending    = false;

static bool i2cRead8(uint8_t reg, uint8_t& out) {
    Wire.beginTransmission(M1_I2C_ADDR);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0) return false;
    if (Wire.requestFrom((int)M1_I2C_ADDR, 1) != 1) return false;
    out = Wire.read();
    return true;
}

static bool i2cRead16x2(uint16_t reg16, uint8_t& b0, uint8_t& b1) {
    Wire.beginTransmission(M1_I2C_ADDR);
    Wire.write((uint8_t)(reg16 >> 8));
    Wire.write((uint8_t)(reg16 & 0xFF));
    if (Wire.endTransmission(false) != 0) return false;
    if (Wire.requestFrom((int)M1_I2C_ADDR, 2) != 2) return false;
    b0 = Wire.read();
    b1 = Wire.read();
    return true;
}

static float pushMedian(float cm) {
    gMedBuf[gMedPos] = cm;
    gMedPos = (gMedPos + 1) % 5;
    if (gMedCount < 5) gMedCount++;
    float tmp[5];
    for (size_t i = 0; i < gMedCount; ++i) tmp[i] = gMedBuf[i];
    for (size_t i = 1; i < gMedCount; ++i) {
        float k = tmp[i];
        int j = (int)i - 1;
        while (j >= 0 && tmp[j] > k) { tmp[j + 1] = tmp[j]; j--; }
        tmp[j + 1] = k;
    }
    return tmp[gMedCount / 2];
}

bool m1TofInit() {
    gM1Sensor.ready = false;
    gSensorType     = 0;
    gMedCount       = 0;
    gMedPos         = 0;
    gConsecNear     = 0;
    gConsecFar      = 0;
    gConsecErr      = 0;

    Wire.end();
    delay(5);
    Wire.begin(M1_I2C_SDA, M1_I2C_SCL, M1_I2C_FREQ_HZ);
    Wire.setTimeOut(40);

    Wire.beginTransmission(M1_I2C_ADDR);
    if (Wire.endTransmission() != 0) {
        snprintf(gM1Sensor.modelName, sizeof(gM1Sensor.modelName), "SEM SENSOR");
        Serial.println("[TOF] Sensor not found at 0x29 (auto-retry every 3s)");
        return false;
    }

    uint8_t c0 = 0, c1 = 0;
    if (i2cRead8(0xC0, c0) && i2cRead8(0xC1, c1) && c0 == 0xEE && c1 == 0xAA) {
        gL0x.setBus(&Wire);
        gL0x.setAddress(M1_I2C_ADDR);
        gL0x.setTimeout(350);
        if (gL0x.init()) {
            gL0x.setMeasurementTimingBudget(50000);
            gL0x.startContinuous(100);
            gSensorType          = 1;
            gM1Sensor.ready      = true;
            gM1Sensor.maxRangeCm = 200.0f;
            snprintf(gM1Sensor.modelName, sizeof(gM1Sensor.modelName), "VL53L0X");
            Serial.println("[TOF] VL53L0X detected");
            return true;
        }
    }

    uint8_t mId = 0, mType = 0;
    if (i2cRead16x2(0x010F, mId, mType) && mId == 0xEA && mType == 0xCC) {
        gL1x.setBus(&Wire);
        gL1x.setAddress(M1_I2C_ADDR);
        gL1x.setTimeout(350);
        if (gL1x.init()) {
            gL1x.setDistanceMode(VL53L1X::Long);
            gL1x.setMeasurementTimingBudget(50000);
            gL1x.startContinuous(100);
            gSensorType          = 2;
            gM1Sensor.ready      = true;
            gM1Sensor.maxRangeCm = 400.0f;
            snprintf(gM1Sensor.modelName, sizeof(gM1Sensor.modelName), "VL53L1X");
            Serial.println("[TOF] VL53L1X detected");
            return true;
        }
    }

    snprintf(gM1Sensor.modelName, sizeof(gM1Sensor.modelName), "INCOMPATIVEL");
    Serial.println("[ERR] Incompatible I2C sensor at 0x29");
    return false;
}

bool m1TofConsumeAutoGreetTrigger() {
    if (gGreetPending) {
        gGreetPending = false;
        return true;
    }
    return false;
}

void m1TofTick() {
    uint32_t now = millis();
    if (!gM1Sensor.ready) {
        if (now - gLastReconnectMs >= 3000UL) {
            gLastReconnectMs = now;
            m1TofInit();
        }
        return;
    }

    if (now - gLastMeasureMs < 150UL) return;
    gLastMeasureMs = now;

    bool valid = false, oor = false, err = false;
    uint16_t mm = 0;
    float cm = gM1Sensor.distanceCm;

    if (gSensorType == 1) {
        mm = gL0x.readRangeContinuousMillimeters();
        if (gL0x.timeoutOccurred() || mm == 65535) err = true;
        else if (mm >= 8190 || mm > 2100) { oor = true; cm = gM1Sensor.maxRangeCm; }
        else { valid = true; cm = pushMedian(mm / 10.0f); }
    } else if (gSensorType == 2) {
        mm = gL1x.read(true);
        if (gL1x.timeoutOccurred()) err = true;
        else {
            auto st = gL1x.ranging_data.range_status;
            if (st == VL53L1X::RangeValid || st == VL53L1X::RangeValidMinRangeClipped) {
                valid = true; cm = pushMedian(mm / 10.0f);
            } else if (st == VL53L1X::SignalFail || st == VL53L1X::OutOfBoundsFail ||
                       st == VL53L1X::WrapTargetFail) {
                oor = true; cm = gM1Sensor.maxRangeCm;
            }
        }
    }

    if (err) {
        gConsecErr++;
        if (gConsecErr >= 3) {
            gM1Sensor.ready = false;
            gLastReconnectMs = now;
            Serial.println("[WARN] ToF communication lost — auto-retrying");
        }
        return;
    }
    gConsecErr           = 0;
    gM1Sensor.rawMm      = mm;
    gM1Sensor.valid      = valid;
    gM1Sensor.outOfRange = oor;
    if (valid || oor) gM1Sensor.distanceCm = cm;

    if (!valid && !oor) return;

    float onCm  = gM1Cfg.presenceCm;
    float offCm = onCm + 5.0f;

    if (oor || cm > offCm) {
        gConsecFar++;
        gConsecNear = 0;
        if (gM1Sensor.presence && gConsecFar >= 2) {
            if (gFarSinceMs == 0) gFarSinceMs = now;
            if (now - gFarSinceMs >= (uint32_t)gM1Cfg.aloneReturnSec * 1000UL) {
                gM1Sensor.presence = false;
                gGreetArmed        = true; // Re-arm auto-greet only after person leaves
                gFarSinceMs        = 0;
            }
        }
    } else if (cm <= onCm) {
        gConsecNear++;
        gConsecFar  = 0;
        gFarSinceMs = 0;
        if (!gM1Sensor.presence && gConsecNear >= 2) {
            gM1Sensor.presence = true;
            if (gM1Cfg.autoGreet && gGreetArmed && strlen(gM1Cfg.greetText) > 0) {
                gGreetArmed   = false; // Never repeat continuously while staying near
                gGreetPending = true;
            }
        }
    } else {
        gConsecNear = 0;
        gConsecFar  = 0;
    }
}

// ============================================================================
// 2. AudioManager (ESP_I2S -> MAX98357A on BCLK=4, LRC=5, DOUT=6)
// ============================================================================
static I2SClass  gI2s;
static bool      gAudioReady    = false;
static bool      gAudioPlaying  = false;
static volatile bool gStopFlag  = false;
static uint32_t  gCurrentRate   = M1_AUDIO_RATE;

bool m1AudioInit() {
    Serial.printf("[AUDIO] Init I2S MAX98357A: BCLK=GPIO%d LRC=GPIO%d DOUT=GPIO%d\n",
                  M1_I2S_BCLK, M1_I2S_LRC, M1_I2S_DOUT);
    gI2s.end();
    gI2s.setPins(M1_I2S_BCLK, M1_I2S_LRC, M1_I2S_DOUT);
    // Stereo mode with duplicated L+R samples guarantees MAX98357A outputs audio
    // regardless of whether SD pin selects Left, Right, or (L+R)/2.
    if (!gI2s.begin(I2S_MODE_STD, M1_AUDIO_RATE, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO)) {
        gAudioReady = false;
        Serial.println("[ERROR] Failed to initialize I2S for MAX98357A");
        return false;
    }
    gCurrentRate = M1_AUDIO_RATE;
    gAudioReady  = true;
    Serial.println("[AUDIO] MAX98357A interface initialized (24 kHz 16-bit stereo L+R)");
    return true;
}

bool m1AudioIsPlaying() { return gAudioPlaying; }

void m1AudioStop() {
    gStopFlag = true;
}

void m1AudioSetVolume(uint8_t vol0to100) {
    if (vol0to100 > 100) vol0to100 = 100;
    gM1Cfg.volume = vol0to100;
}

static void configureSampleRateIfNeeded(uint32_t rate) {
    if (rate < 8000 || rate > 48000) rate = M1_AUDIO_RATE;
    if (rate != gCurrentRate && gAudioReady) {
        gI2s.configureTX(rate, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO);
        gCurrentRate = rate;
    }
}

bool m1AudioPlayTestChime() {
    if (!gAudioReady && !m1AudioInit()) return false;
    configureSampleRateIfNeeded(M1_AUDIO_RATE);
    gStopFlag     = false;
    gAudioPlaying = true;
    Serial.println("[AUDIO] Playing MAX98357A test chime (523 Hz -> 784 Hz, stereo L+R)");

    const float freqs[2] = { 523.25f, 783.99f };
    int16_t buf[512]; // 256 stereo frames (L+R)
    float gain = (gM1Cfg.volume / 100.0f) * 18000.0f;

    for (int n = 0; n < 2 && !gStopFlag; ++n) {
        uint32_t totalSamples = (M1_AUDIO_RATE * 220UL) / 1000UL;
        uint32_t idx = 0;
        while (idx < totalSamples && !gStopFlag) {
            size_t chunk = min((size_t)256, (size_t)(totalSamples - idx));
            for (size_t i = 0; i < chunk; ++i) {
                float env = 1.0f;
                if (idx + i < 400) env = (float)(idx + i) / 400.0f;
                if (totalSamples - (idx + i) < 400) env = (float)(totalSamples - (idx + i)) / 400.0f;
                float s = sinf(2.0f * 3.1415926f * freqs[n] * (float)(idx + i) / (float)M1_AUDIO_RATE);
                int16_t v = (int16_t)(s * gain * env);
                buf[i * 2]     = v;
                buf[i * 2 + 1] = v;
            }
            gI2s.write((const uint8_t*)buf, chunk * 2 * sizeof(int16_t));
            idx += chunk;
        }
    }

    memset(buf, 0, sizeof(buf));
    gI2s.write((const uint8_t*)buf, sizeof(buf));
    gAudioPlaying = false;
    Serial.println("[AUDIO] Test chime completed");
    return true;
}

bool m1AudioStreamWavFromClient(Client* stream, int contentLength, void (*serviceCb)()) {
    if (!stream || (!gAudioReady && !m1AudioInit())) return false;

    // Read standard 44-byte WAV header (or skip to "data" chunk cleanly)
    uint8_t hdr[44];
    size_t got = 0;
    uint32_t t0 = millis();
    while (got < 44 && (millis() - t0 < 3000)) {
        if (stream->available()) {
            got += stream->readBytes(hdr + got, 44 - got);
        } else {
            delay(2);
        }
    }
    if (got < 44 || memcmp(hdr, "RIFF", 4) != 0 || memcmp(hdr + 8, "WAVE", 4) != 0) {
        Serial.println("[ERR] Invalid WAV header received from TTS backend");
        return false;
    }

    uint16_t channels   = (uint16_t)(hdr[22] | (hdr[23] << 8));
    uint32_t sampleRate = (uint32_t)(hdr[24] | (hdr[25] << 8) | (hdr[26] << 16) | (hdr[27] << 24));
    uint16_t bitsPerSmp = (uint16_t)(hdr[34] | (hdr[35] << 8));

    if (bitsPerSmp != 16 || (channels != 1 && channels != 2)) {
        Serial.printf("[ERR] Unsupported WAV format: %u ch, %u-bit\n", channels, bitsPerSmp);
        return false;
    }

    configureSampleRateIfNeeded(sampleRate);
    Serial.printf("[AUDIO] Playback started (%lu Hz, %u-bit, %u ch)\n",
                  (unsigned long)sampleRate, bitsPerSmp, channels);

    gStopFlag     = false;
    gAudioPlaying = true;

    uint8_t  rawBuf[1024];
    int16_t  outBuf[1024]; // Up to 512 stereo frames (L+R)
    int      remaining = (contentLength > 44) ? (contentLength - 44) : -1;
    uint32_t idleStart = millis();
    uint32_t playStart = millis();
    size_t   totalWritten = 0;
    float    volScale  = gM1Cfg.volume / 100.0f;

    while (!gStopFlag && (remaining != 0)) {
        if (serviceCb) serviceCb();

        int avail = stream->available();
        if (avail <= 0) {
            if (!stream->connected() || (millis() - idleStart > 2500)) break;
            delay(2);
            continue;
        }
        idleStart = millis();

        size_t toRead = min((size_t)avail, sizeof(rawBuf));
        if (remaining > 0 && (int)toRead > remaining) toRead = (size_t)remaining;
        toRead &= ~((channels == 2) ? 3U : 1U); // Align to frame size
        if (toRead == 0) continue;

        size_t n = stream->readBytes(rawBuf, toRead);
        if (remaining > 0) remaining -= (int)n;

        size_t outCount = 0;
        uint64_t sumSq  = 0;
        volScale = gM1Cfg.volume / 100.0f;

        if (channels == 1) {
            const int16_t* in16 = reinterpret_cast<const int16_t*>(rawBuf);
            size_t samples = n / 2;
            for (size_t i = 0; i < samples; ++i) {
                int32_t s = (int32_t)((float)in16[i] * volScale);
                if (s > 32767) s = 32767;
                if (s < -32768) s = -32768;
                outBuf[outCount++] = (int16_t)s; // Left
                outBuf[outCount++] = (int16_t)s; // Right
                sumSq += (uint64_t)((int64_t)s * (int64_t)s);
            }
        } else {
            const int16_t* in16 = reinterpret_cast<const int16_t*>(rawBuf);
            size_t frames = n / 4;
            for (size_t i = 0; i < frames; ++i) {
                int32_t l = (int32_t)((float)in16[i * 2] * volScale);
                int32_t r = (int32_t)((float)in16[i * 2 + 1] * volScale);
                l = constrain(l, -32768, 32767);
                r = constrain(r, -32768, 32767);
                outBuf[outCount++] = (int16_t)l;
                outBuf[outCount++] = (int16_t)r;
                int32_t m = (l + r) / 2;
                sumSq += (uint64_t)((int64_t)m * (int64_t)m);
            }
        }

        if (outCount > 0) {
            // Approximate RMS amplitude -> 0..4 mouth openness
            size_t monoFrames = outCount / 2;
            float rms = sqrtf((float)(sumSq / monoFrames));
            uint8_t lvl = 0;
            if (rms > 6500.0f)      lvl = 4;
            else if (rms > 3500.0f) lvl = 3;
            else if (rms > 1600.0f) lvl = 2;
            else if (rms > 450.0f)  lvl = 1;
            m1SmileySetMouthLevel(lvl);

            totalWritten += gI2s.write((const uint8_t*)outBuf, outCount * sizeof(int16_t));
        }
    }

    // Flush short silence & close mouth
    memset(outBuf, 0, sizeof(outBuf));
    gI2s.write((const uint8_t*)outBuf, 512 * sizeof(int16_t));
    m1SmileySetMouthLevel(0);
    gAudioPlaying = false;
    Serial.printf("[AUDIO] Playback completed (%u bytes I2S in %lu ms)\n",
                  (unsigned)totalWritten, (unsigned long)(millis() - playStart));
    return !gStopFlag;
}

// ============================================================================
// 3. TTSManager (Bounded FIFO Queue + Session History + HTTP WAV Stream)
// ============================================================================
struct TtsJob {
    char text[M1_MAX_TEXT_LEN + 1];
    char voice[48];
    int  volumeOverride;
};

static TtsJob  gQueue[M1_QUEUE_CAPACITY];
static size_t  gQHead = 0, gQTail = 0, gQCount = 0;
static char    gHistory[M1_HISTORY_MAX][M1_MAX_TEXT_LEN + 1];
static size_t  gHistCount = 0;
static char    gTtsStatus[48] = "IDLE";

static void pushHistory(const char* text) {
    if (gHistCount < M1_HISTORY_MAX) {
        snprintf(gHistory[gHistCount++], M1_MAX_TEXT_LEN + 1, "%s", text);
    } else {
        for (size_t i = 1; i < M1_HISTORY_MAX; ++i) {
            memcpy(gHistory[i - 1], gHistory[i], M1_MAX_TEXT_LEN + 1);
        }
        snprintf(gHistory[M1_HISTORY_MAX - 1], M1_MAX_TEXT_LEN + 1, "%s", text);
    }
}

size_t m1TtsGetHistoryCount() { return gHistCount; }
const char* m1TtsGetHistoryItem(size_t idx) {
    return (idx < gHistCount) ? gHistory[idx] : "";
}
const char* m1TtsGetStatus() { return gTtsStatus; }

bool m1TtsEnqueue(const char* text, const char* voiceOverride, int volOverride) {
    if (!text || strlen(text) == 0) return false;
    if (gQCount >= M1_QUEUE_CAPACITY) {
        Serial.println("[WARN] TTS queue full; dropping oldest message");
        gQHead = (gQHead + 1) % M1_QUEUE_CAPACITY;
        gQCount--;
    }

    TtsJob& job = gQueue[gQTail];
    snprintf(job.text, sizeof(job.text), "%s", text);
    snprintf(job.voice, sizeof(job.voice), "%s",
             (voiceOverride && voiceOverride[0]) ? voiceOverride : gM1Cfg.voice);
    job.volumeOverride = volOverride;

    gQTail = (gQTail + 1) % M1_QUEUE_CAPACITY;
    gQCount++;
    pushHistory(job.text);
    Serial.printf("[TTS] Message queued (%u chars)\n", (unsigned)strlen(job.text));
    return true;
}

void m1TtsStopAll() {
    gQHead = gQTail = gQCount = 0;
    m1AudioStop();
    snprintf(gTtsStatus, sizeof(gTtsStatus), "STOPPED");
}

static String jsonEscape(const char* s) {
    String out;
    out.reserve(strlen(s) + 16);
    for (size_t i = 0; s[i]; ++i) {
        char c = s[i];
        if (c == '"' || c == '\\') { out += '\\'; out += c; }
        else if (c == '\n') out += "\\n";
        else if (c == '\r') continue;
        else out += c;
    }
    return out;
}

void m1TtsTick(void (*serviceCb)()) {
    if (gQCount == 0 || m1AudioIsPlaying()) return;

    TtsJob job = gQueue[gQHead];
    gQHead = (gQHead + 1) % M1_QUEUE_CAPACITY;
    gQCount--;

    uint8_t prevVol = gM1Cfg.volume;
    if (job.volumeOverride >= 0 && job.volumeOverride <= 100) {
        m1AudioSetVolume((uint8_t)job.volumeOverride);
    }

    snprintf(gTtsStatus, sizeof(gTtsStatus), "PROCESSING");
    m1SmileySetState(MARK1_PROCESSING);
    m1SmileyTick(m1WifiIsConnected(), gM1Sensor.ready);

    if (!m1WifiIsConnected() || strlen(gM1Cfg.ttsUrl) < 8) {
        Serial.println("[WARN] Wi-Fi offline or TTS URL unset — showing text on display only");
        snprintf(gTtsStatus, sizeof(gTtsStatus), "TEXT_ONLY (NO_TTS)");
        m1SmileySetState(MARK1_SPEAKING, job.text);
        uint32_t t0 = millis();
        while (millis() - t0 < 3000) {
            if (serviceCb) serviceCb();
            m1SmileyTick(m1WifiIsConnected(), gM1Sensor.ready);
            delay(20);
        }
        m1AudioSetVolume(prevVol);
        m1SmileySetState(gM1Sensor.presence ? MARK1_HAPPY : MARK1_ALONE);
        return;
    }

    String cleanUrl = String(gM1Cfg.ttsUrl);
    cleanUrl.trim();
    if (cleanUrl.length() < 8) {
        Serial.println("[ERROR] TTS URL vazia ou invalida.");
        snprintf(gTtsStatus, sizeof(gTtsStatus), "INVALID_URL");
        m1AudioSetVolume(prevVol);
        m1SmileySetState(gM1Sensor.presence ? MARK1_HAPPY : MARK1_ALONE);
        return;
    }

    Serial.printf("[AUDIO] Requesting speech from %s\n", cleanUrl.c_str());
    HTTPClient http;
    http.setConnectTimeout(5000);
    http.setTimeout(20000);

    if (!http.begin(cleanUrl)) {
        Serial.printf("[ERROR] http.begin() failed for URL: '%s'\n", cleanUrl.c_str());
        snprintf(gTtsStatus, sizeof(gTtsStatus), "HTTP_BEGIN_FAIL");
        m1SmileySetState(MARK1_AUDIO_ERROR, "URL TTS invalida");
        m1SmileyTick(m1WifiIsConnected(), gM1Sensor.ready);
        delay(1500);
        m1AudioSetVolume(prevVol);
        m1SmileySetState(gM1Sensor.presence ? MARK1_HAPPY : MARK1_ALONE);
        return;
    }

    http.addHeader("Content-Type", "application/json");
    String body = "{\"text\":\"" + jsonEscape(job.text) +
                  "\",\"language\":\"pt-BR\",\"voice\":\"" + jsonEscape(job.voice) +
                  "\",\"speed\":" + String(gM1Cfg.speed, 2) +
                  ",\"sample_rate\":24000}";

    int code = http.POST(body);
    if (code == 200) {
        int len = http.getSize();
        Serial.printf("[AUDIO] TTS HTTP 200 OK (%d bytes) — playing via MAX98357A...\n", len);
        snprintf(gTtsStatus, sizeof(gTtsStatus), "SPEAKING");
        m1SmileySetState(MARK1_SPEAKING, job.text);
        m1SmileyTick(m1WifiIsConnected(), gM1Sensor.ready);

        Client* stream = http.getStreamPtr();
        bool ok = m1AudioStreamWavFromClient(stream, len, serviceCb);
        Serial.println(ok ? "[SUCCESS] Audio playback completed" : "[WARN] Audio playback interrupted");
        snprintf(gTtsStatus, sizeof(gTtsStatus), "IDLE");
    } else {
        Serial.printf("[ERROR] TTS backend HTTP error: %d (%s)\n", code, http.errorToString(code).c_str());
        snprintf(gTtsStatus, sizeof(gTtsStatus), "TTS_HTTP_%d", code);
        m1SmileySetState(MARK1_AUDIO_ERROR, "Erro TTS HTTP");
        m1SmileyTick(m1WifiIsConnected(), gM1Sensor.ready);
        delay(1500);
    }

    http.end();
    m1AudioSetVolume(prevVol);
    Serial.println("[UI] Returning to presence state");
    m1SmileySetState(gM1Sensor.presence ? MARK1_HAPPY : MARK1_ALONE);
}

#endif // FIRMWARE_MODE_MARK1_VOICE
