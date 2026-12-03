#if defined(FIRMWARE_MODE_TOF) && FIRMWARE_MODE_TOF

#include <Arduino.h>
#include "hardware_config.h"
#include "firmware_config.h"
#include "tof_sensor.h"
#include "tof_dashboard.h"

static constexpr uint32_t MEASURE_INTERVAL_MS   = 150;
static constexpr uint32_t RECONNECT_INTERVAL_MS = 3000;
static constexpr uint32_t SERIAL_LOG_INTERVAL_MS = 1000;

static uint32_t gLastMeasureMs   = 0;
static uint32_t gLastReconnectMs = 0;
static uint32_t gLastSerialLogMs = 0;
static float    gSmoothDisplayCm = 0.0f;
static bool     gSmoothInit      = false;
static String   gTofCmdBuf;

static const char* presenceToLogStr(TofPresenceState s) {
    switch (s) {
        case PRESENCE_DETECTED: return "DETECTED";
        case PRESENCE_NONE:     return "NONE";
        case PRESENCE_ERROR:    return "ERROR";
        default:                return "WAITING";
    }
}

static void printTofHelp() {
    Serial.println("========== ToF VL53L0X/VL53L1X SERIAL COMMANDS =============");
    Serial.println("  help          - Show this command list");
    Serial.println("  info          - Show hardware, I2C, sensor model & IDs");
    Serial.println("  scan          - Run I2C bus scan & re-identify sensor");
    Serial.println("  reinit        - Full sensor re-detection & driver reload");
    Serial.println("  threshold N   - Set presence threshold in cm (10..350)");
    Serial.println("  rot 0|1|2|3   - Change display rotation");
    Serial.println("  bgr           - Toggle RGB/BGR color order");
    Serial.println("  invert        - Toggle display color inversion");
    Serial.println("============================================================");
}

static void printTofInfo() {
    Serial.println("==================== ToF SYSTEM STATUS =====================");
    Serial.printf("[CHIP]   %s | Flash: %lu MB | PSRAM: %lu MB | Heap: %lu KB\n",
                  ESP.getChipModel(),
                  (unsigned long)(ESP.getFlashChipSize() / (1024UL * 1024UL)),
                  (unsigned long)(ESP.getPsramSize() / (1024UL * 1024UL)),
                  (unsigned long)(ESP.getFreeHeap() / 1024UL));
    Serial.printf("[I2C]    SDA=GPIO%d | SCL=GPIO%d | Addr=0x%02X | Found=%s\n",
                  TOF_I2C_SDA_PIN, TOF_I2C_SCL_PIN, TOF_I2C_ADDRESS,
                  gTofInfo.deviceFoundAt0x29 ? "YES" : "NO");
    Serial.printf("[TOF]    Model=%s | Init=%s | MaxRange=%.0f cm | Threshold=%.0f cm\n",
                  gTofInfo.modelName,
                  gTofInfo.initialized ? "OK" : "FAILED",
                  gTofInfo.maxRangeCm,
                  tofGetPresenceThreshold());
    Serial.printf("[TOF]    Regs: L0X(0xC0=0x%02X,0xC2=0x%02X) L1X(0x010F=0x%04X)\n",
                  gTofInfo.regL0xModelId, gTofInfo.regL0xRevId,
                  (unsigned)gTofInfo.regL1xModelWord);
    Serial.printf("[STATUS] %s\n", gTofInfo.lastError);
    Serial.println("============================================================");
}

static bool attemptFullSensorDetection(bool updateBootSteps) {
    if (updateBootSteps) tofUpdateBootStep(2, STEP_RUNNING);
    tofInitI2cBus();
    if (updateBootSteps) tofUpdateBootStep(2, STEP_OK, "I2C GPIO1/GPIO2 100kHz OK");

    if (updateBootSteps) tofUpdateBootStep(3, STEP_RUNNING);
    bool found = tofScanI2cBus();
    if (!found) {
        if (updateBootSteps) tofUpdateBootStep(3, STEP_FAIL, "Sensor nao encontrado (0x29)");
        return false;
    }
    if (updateBootSteps) tofUpdateBootStep(3, STEP_OK, "Dispositivo encontrado 0x29");

    if (updateBootSteps) tofUpdateBootStep(4, STEP_RUNNING);
    TofSensorModel model = tofIdentifyModel();
    if (model != TOF_MODEL_VL53L0X && model != TOF_MODEL_VL53L1X) {
        if (updateBootSteps) tofUpdateBootStep(4, STEP_FAIL, "Dispositivo incompativel");
        return false;
    }
    if (updateBootSteps) {
        char mBuf[32];
        snprintf(mBuf, sizeof(mBuf), "Modelo: %s", gTofInfo.modelName);
        tofUpdateBootStep(4, STEP_OK, mBuf);
    }

    if (updateBootSteps) tofUpdateBootStep(5, STEP_RUNNING);
    if (!tofLoadAndInitDriver()) {
        if (updateBootSteps) tofUpdateBootStep(5, STEP_FAIL, "Falha ao carregar driver");
        return false;
    }
    if (updateBootSteps) {
        char dBuf[32];
        snprintf(dBuf, sizeof(dBuf), "Driver %s ativo", gTofInfo.modelName);
        tofUpdateBootStep(5, STEP_OK, dBuf);
    }

    if (updateBootSteps) tofUpdateBootStep(6, STEP_RUNNING);
    TofMeasurement first = {};
    bool validFirst = tofValidateFirstReading(first);
    if (updateBootSteps) {
        tofUpdateBootStep(6, validFirst ? STEP_OK : STEP_WARN,
                          validFirst ? "Primeira leitura validada" : "Aguardando alvo valido");
    }

    gSmoothInit = false;
    return true;
}

static void handleTofCommand(String cmd) {
    cmd.trim();
    cmd.toLowerCase();
    if (cmd.length() == 0) return;

    Serial.printf("[CMD] > %s\n", cmd.c_str());

    if (cmd == "help" || cmd == "?") {
        printTofHelp();
    } else if (cmd == "info") {
        printTofInfo();
    } else if (cmd == "scan" || cmd == "reinit") {
        tofUpdateDashboardHeader("BUSCANDO", PRESENCE_WAITING, true);
        tofUpdateDashboardPresence(PRESENCE_WAITING, true, "Reidentificando sensor...");
        attemptFullSensorDetection(false);
        tofUpdateDashboardHeader(gTofInfo.modelName,
                                 gTofInfo.initialized ? PRESENCE_WAITING : PRESENCE_ERROR, false);
    } else if (cmd.startsWith("threshold ")) {
        float cm = cmd.substring(10).toFloat();
        tofSetPresenceThreshold(cm);
        tofUpdateDashboardThreshold(tofGetPresenceThreshold());
    } else if (cmd == "rot 0" || cmd == "rot 1" || cmd == "rot 2" || cmd == "rot 3") {
        tofDisplaySetRotation((uint8_t)(cmd.charAt(4) - '0'));
    } else if (cmd == "bgr") {
        tofDisplayToggleBgr();
    } else if (cmd == "invert") {
        tofDisplayToggleInvert();
    } else {
        Serial.printf("[ERR] Unknown command '%s'. Type 'help'.\n", cmd.c_str());
    }
}

void tofModeSetup() {
    Serial.begin(SERIAL_BAUD_RATE);
    uint32_t waitStart = millis();
    while (!Serial && (millis() - waitStart < 1500)) delay(10);

    Serial.println();
    Serial.println("============================================================");
    Serial.printf("[BOOT] %s N16R8\n", ESP.getChipModel());
    Serial.printf("[BOOT] %s v%s — %s\n", FIRMWARE_PROJECT_NAME, FIRMWARE_VERSION, PROFILE_NAME);
    Serial.println("============================================================");

    // Step 1 & 2: ESP32-S3 & ILI9341 Display
    tofDisplayInit();
    tofDrawBootScreen();
    tofUpdateBootStep(0, STEP_OK, "ESP32-S3 N16R8 pronto");
    tofUpdateBootStep(1, STEP_OK, "ILI9341 240x320 Retrato OK");

    // Steps 3..7: I2C Scan, Register Autodetect, Driver Load, First Reading
    bool ok = attemptFullSensorDetection(true);

    // Step 8: Enter live monitoring dashboard (even if sensor missing -> shows error & auto-retries)
    tofUpdateBootStep(7, ok ? STEP_OK : STEP_WARN,
                      ok ? "Iniciando dashboard..." : "Modo recuperacao (3s)");
    delay(400);

    tofDrawDashboardStatic();
    if (ok) {
        tofUpdateDashboardHeader(gTofInfo.modelName, PRESENCE_WAITING, false);
        tofUpdateDashboardGauge(0.0f, gTofInfo.maxRangeCm, false, false, PRESENCE_WAITING, false);
        tofUpdateDashboardPresence(PRESENCE_WAITING, false, "Aguardando primeira leitura...");
        Serial.println("[SYSTEM] Running normally");
    } else {
        tofUpdateDashboardHeader(gTofInfo.modelName, PRESENCE_ERROR, true);
        tofUpdateDashboardGauge(0.0f, gTofInfo.maxRangeCm, false, false, PRESENCE_ERROR, true);
        tofUpdateDashboardPresence(PRESENCE_ERROR, true, gTofInfo.lastError);
        Serial.println("[SYSTEM] Sensor unavailable — retrying every 3 seconds");
    }

    gLastReconnectMs = millis();
    printTofHelp();
}

void tofModeLoop() {
    // Non-blocking serial command handling
    while (Serial.available() > 0) {
        char c = (char)Serial.read();
        if (c == '\r') continue;
        if (c == '\n') {
            handleTofCommand(gTofCmdBuf);
            gTofCmdBuf = "";
        } else if (gTofCmdBuf.length() < 64) {
            gTofCmdBuf += c;
        }
    }

    uint32_t now = millis();

    // Auto-recovery every 3 seconds when sensor is offline / incompatible
    if (!gTofInfo.initialized) {
        if (now - gLastReconnectMs >= RECONNECT_INTERVAL_MS) {
            gLastReconnectMs = now;
            Serial.println("[TOF] Attempting automatic reconnection (3s interval)...");
            tofUpdateDashboardHeader("BUSCANDO", PRESENCE_WAITING, true);
            tofUpdateDashboardPresence(PRESENCE_WAITING, true, "Tentando reconectar 0x29...");

            if (attemptFullSensorDetection(false)) {
                Serial.println("[SYSTEM] Sensor recovered automatically!");
                tofUpdateDashboardHeader(gTofInfo.modelName, PRESENCE_WAITING, false);
            } else {
                tofUpdateDashboardHeader(gTofInfo.modelName, PRESENCE_ERROR, false);
                tofUpdateDashboardGauge(0.0f, gTofInfo.maxRangeCm, false, false, PRESENCE_ERROR, false);
                tofUpdateDashboardPresence(PRESENCE_ERROR, false, gTofInfo.lastError);
            }
        }
        delay(10);
        return;
    }

    // Periodic non-blocking ToF measurement (150 ms)
    if (now - gLastMeasureMs >= MEASURE_INTERVAL_MS) {
        gLastMeasureMs = now;

        TofMeasurement m = tofReadMeasurement();

        if (m.commError) {
            tofUpdateDashboardHeader(gTofInfo.modelName, m.presence, !gTofInfo.initialized);
            tofUpdateDashboardGauge(0.0f, gTofInfo.maxRangeCm, false, false, m.presence, !gTofInfo.initialized);
            tofUpdateDashboardPresence(m.presence, !gTofInfo.initialized, gTofInfo.lastError);
            if (!gTofInfo.initialized) {
                gLastReconnectMs = now;
                Serial.println("[ERR] Communication lost — entering 3s auto-recovery loop");
            }
            return;
        }

        // Smooth visual needle interpolation (alpha = 0.45 for responsive & fluid arc)
        if (m.valid) {
            if (!gSmoothInit) {
                gSmoothDisplayCm = m.filteredCm;
                gSmoothInit = true;
            } else {
                gSmoothDisplayCm = gSmoothDisplayCm * 0.55f + m.filteredCm * 0.45f;
            }
        } else if (m.outOfRange) {
            gSmoothDisplayCm = gTofInfo.maxRangeCm;
        }

        char subDetail[40];
        if (m.valid) {
            snprintf(subDetail, sizeof(subDetail), "Leitura: %u mm (%.1f cm)",
                     (unsigned)m.rawMm, m.filteredCm);
        } else if (m.outOfRange) {
            snprintf(subDetail, sizeof(subDetail), "Fora de alcance (> %.0f cm)", gTofInfo.maxRangeCm);
        } else {
            snprintf(subDetail, sizeof(subDetail), "Status: %s", m.statusText);
        }

        tofUpdateDashboardHeader(gTofInfo.modelName, m.presence, false);
        tofUpdateDashboardGauge(m.valid ? gSmoothDisplayCm : m.filteredCm,
                                gTofInfo.maxRangeCm,
                                m.valid,
                                m.outOfRange,
                                m.presence,
                                false);
        tofUpdateDashboardPresence(m.presence, false, subDetail);

        // Structured serial telemetry every 1s
        if (now - gLastSerialLogMs >= SERIAL_LOG_INTERVAL_MS) {
            gLastSerialLogMs = now;
            if (m.valid) {
                Serial.printf("[DISTANCE] %u mm\n", (unsigned)m.rawMm);
                Serial.printf("[DISTANCE] %.1f cm\n", m.filteredCm);
                Serial.printf("[PRESENCE] %s\n", presenceToLogStr(m.presence));
            } else if (m.outOfRange) {
                Serial.printf("[DISTANCE] OUT_OF_RANGE (> %.0f cm)\n", gTofInfo.maxRangeCm);
                Serial.printf("[PRESENCE] %s\n", presenceToLogStr(m.presence));
            } else {
                Serial.printf("[WARN] Invalid reading (%s) — keeping presence=%s\n",
                              m.statusText, presenceToLogStr(m.presence));
            }
        }
    }

    delay(5);
}

#endif // FIRMWARE_MODE_TOF
