#if defined(FIRMWARE_MODE_TOF) && FIRMWARE_MODE_TOF

#include "tof_sensor.h"
#include <Wire.h>
#include <VL53L0X.h>
#include <VL53L1X.h>

TofSensorInfo gTofInfo = {
    TOF_MODEL_NONE,
    false,
    false,
    0,
    0,
    0,
    0,
    200.0f,
    "BUSCANDO",
    "Not initialized"
};

static VL53L0X gVl53l0x;
static VL53L1X gVl53l1x;

// 5-sample median filter buffer
static constexpr size_t MEDIAN_WIN = 5;
static float  gMedianBuf[MEDIAN_WIN] = {0};
static size_t gMedianCount = 0;
static size_t gMedianIdx   = 0;

// Presence hysteresis & consecutive confirmation
static float            gPresenceOnCm      = TOF_PRESENCE_ON_CM;
static float            gPresenceOffCm     = TOF_PRESENCE_OFF_CM;
static TofPresenceState gPresenceState     = PRESENCE_WAITING;
static uint8_t          gConsecNear        = 0;
static uint8_t          gConsecFar         = 0;
static uint8_t          gConsecCommErrors  = 0;
static bool             gHasValidReading   = false;
static float            gLastFilteredCm    = 0.0f;

static bool i2cReadReg8(uint8_t addr, uint8_t reg, uint8_t& val) {
    Wire.beginTransmission(addr);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0) {
        return false;
    }
    if (Wire.requestFrom((int)addr, 1) != 1) {
        return false;
    }
    val = Wire.read();
    return true;
}

static bool i2cReadReg16_2Bytes(uint8_t addr, uint16_t reg16, uint8_t& b0, uint8_t& b1) {
    Wire.beginTransmission(addr);
    Wire.write((uint8_t)(reg16 >> 8));
    Wire.write((uint8_t)(reg16 & 0xFF));
    if (Wire.endTransmission(false) != 0) {
        return false;
    }
    if (Wire.requestFrom((int)addr, 2) != 2) {
        return false;
    }
    b0 = Wire.read();
    b1 = Wire.read();
    return true;
}

void tofResetFilterAndPresence() {
    gMedianCount      = 0;
    gMedianIdx        = 0;
    gPresenceState    = PRESENCE_WAITING;
    gConsecNear       = 0;
    gConsecFar        = 0;
    gConsecCommErrors = 0;
    gHasValidReading  = false;
    gLastFilteredCm   = 0.0f;
}

void tofSetPresenceThreshold(float onCm) {
    if (onCm < 10.0f) onCm = 10.0f;
    if (onCm > 350.0f) onCm = 350.0f;
    gPresenceOnCm  = onCm;
    gPresenceOffCm = onCm + 5.0f;
    Serial.printf("[TOF] Presence threshold updated: ON<=%.1f cm | OFF>%.1f cm\n",
                  gPresenceOnCm, gPresenceOffCm);
}

float tofGetPresenceThreshold() {
    return gPresenceOnCm;
}

void tofInitI2cBus() {
    Wire.end();
    delay(10);
    Wire.begin(TOF_I2C_SDA_PIN, TOF_I2C_SCL_PIN, TOF_I2C_FREQ_HZ);
    Wire.setTimeOut(50);
    Serial.printf("[I2C] SDA: GPIO%d\n", TOF_I2C_SDA_PIN);
    Serial.printf("[I2C] SCL: GPIO%d\n", TOF_I2C_SCL_PIN);
    Serial.printf("[I2C] Frequency: %lu kHz\n", (unsigned long)(TOF_I2C_FREQ_HZ / 1000UL));
}

bool tofScanI2cBus() {
    Serial.println("[I2C] Scanning devices...");
    gTofInfo.deviceFoundAt0x29 = false;
    gTofInfo.i2cDeviceCount    = 0;

    for (uint8_t addr = 0x08; addr <= 0x77; ++addr) {
        Wire.beginTransmission(addr);
        uint8_t err = Wire.endTransmission();
        if (err == 0) {
            gTofInfo.i2cDeviceCount++;
            Serial.printf("[I2C] Device found at 0x%02X\n", addr);
            if (addr == TOF_I2C_ADDRESS) {
                gTofInfo.deviceFoundAt0x29 = true;
            }
        }
    }

    if (!gTofInfo.deviceFoundAt0x29) {
        gTofInfo.model       = TOF_MODEL_NONE;
        gTofInfo.initialized = false;
        snprintf(gTofInfo.modelName, sizeof(gTofInfo.modelName), "SEM SENSOR");
        snprintf(gTofInfo.lastError, sizeof(gTofInfo.lastError), "No I2C device at 0x29");
        Serial.println("[ERR] No ToF sensor found at I2C address 0x29");
        return false;
    }
    return true;
}

TofSensorModel tofIdentifyModel() {
    Serial.println("[TOF] Automatic detection started");
    Serial.println("[TOF] Reading identification registers");

    gTofInfo.model           = TOF_MODEL_NONE;
    gTofInfo.initialized     = false;
    gTofInfo.regL0xModelId   = 0;
    gTofInfo.regL0xRevId     = 0;
    gTofInfo.regL1xModelWord = 0;

    if (!gTofInfo.deviceFoundAt0x29) {
        snprintf(gTofInfo.modelName, sizeof(gTofInfo.modelName), "SEM SENSOR");
        snprintf(gTofInfo.lastError, sizeof(gTofInfo.lastError), "Address 0x29 not responding");
        return TOF_MODEL_NONE;
    }

    // 1) Pure read-only 8-bit register probe for ST VL53L0X:
    //    0xC0 = 0xEE (Model ID), 0xC1 = 0xAA, 0xC2 = 0x10 (Revision ID)
    uint8_t rC0 = 0, rC1 = 0, rC2 = 0;
    bool l0xReadOk = i2cReadReg8(TOF_I2C_ADDRESS, 0xC0, rC0) &&
                     i2cReadReg8(TOF_I2C_ADDRESS, 0xC1, rC1) &&
                     i2cReadReg8(TOF_I2C_ADDRESS, 0xC2, rC2);
    gTofInfo.regL0xModelId = rC0;
    gTofInfo.regL0xRevId   = rC2;

    if (l0xReadOk) {
        Serial.printf("[TOF] VL53L0X probe (0xC0/0xC1/0xC2): 0x%02X / 0x%02X / 0x%02X\n",
                      rC0, rC1, rC2);
    }

    if (l0xReadOk && rC0 == 0xEE && rC1 == 0xAA) {
        gTofInfo.model      = TOF_MODEL_VL53L0X;
        gTofInfo.maxRangeCm = 200.0f;
        snprintf(gTofInfo.modelName, sizeof(gTofInfo.modelName), "VL53L0X");
        snprintf(gTofInfo.lastError, sizeof(gTofInfo.lastError), "OK");
        Serial.println("[TOF] Sensor identified: VL53L0X (Model ID 0xEE)");
        return TOF_MODEL_VL53L0X;
    }

    // 2) Pure read-only 16-bit register probe for ST VL53L1X:
    //    0x010F = 0xEA (Model ID), 0x0110 = 0xCC (Module Type) -> 0xEACC
    uint8_t mId = 0, mType = 0;
    bool l1xReadOk = i2cReadReg16_2Bytes(TOF_I2C_ADDRESS, 0x010F, mId, mType);
    gTofInfo.regL1xModelWord = ((uint16_t)mId << 8) | mType;

    if (l1xReadOk) {
        Serial.printf("[TOF] VL53L1X probe (0x010F..0x0110): 0x%04X\n",
                      (unsigned)gTofInfo.regL1xModelWord);
    }

    if (l1xReadOk && mId == 0xEA && mType == 0xCC) {
        gTofInfo.model      = TOF_MODEL_VL53L1X;
        gTofInfo.maxRangeCm = 400.0f;
        snprintf(gTofInfo.modelName, sizeof(gTofInfo.modelName), "VL53L1X");
        snprintf(gTofInfo.lastError, sizeof(gTofInfo.lastError), "OK");
        Serial.println("[TOF] Sensor identified: VL53L1X (Model Word 0xEACC)");
        return TOF_MODEL_VL53L1X;
    }

    gTofInfo.model = TOF_MODEL_INCOMPATIBLE;
    snprintf(gTofInfo.modelName, sizeof(gTofInfo.modelName), "INCOMPATIVEL");
    snprintf(gTofInfo.lastError, sizeof(gTofInfo.lastError),
             "Unknown ID at 0x29 (C0=%02X, 010F=%04X)", rC0, (unsigned)gTofInfo.regL1xModelWord);
    Serial.printf("[ERR] %s\n", gTofInfo.lastError);
    return TOF_MODEL_INCOMPATIBLE;
}

bool tofLoadAndInitDriver() {
    tofResetFilterAndPresence();

    if (gTofInfo.model == TOF_MODEL_VL53L0X) {
        Serial.println("[TOF] Loading VL53L0X driver");
        gVl53l0x.setBus(&Wire);
        gVl53l0x.setAddress(TOF_I2C_ADDRESS);
        gVl53l0x.setTimeout(400);
        if (!gVl53l0x.init()) {
            gTofInfo.initialized = false;
            snprintf(gTofInfo.lastError, sizeof(gTofInfo.lastError), "VL53L0X init() failed");
            Serial.printf("[ERR] %s\n", gTofInfo.lastError);
            return false;
        }
        gVl53l0x.setMeasurementTimingBudget(50000); // 50 ms budget for stable readings
        gVl53l0x.startContinuous(100);
        gTofInfo.initialized = true;
        Serial.println("[TOF] Initialization successful");
        Serial.printf("[TOF] Nominal maximum range: %.0f cm\n", gTofInfo.maxRangeCm);
        return true;
    }

    if (gTofInfo.model == TOF_MODEL_VL53L1X) {
        Serial.println("[TOF] Loading VL53L1X driver");
        gVl53l1x.setBus(&Wire);
        gVl53l1x.setAddress(TOF_I2C_ADDRESS);
        gVl53l1x.setTimeout(400);
        if (!gVl53l1x.init()) {
            gTofInfo.initialized = false;
            snprintf(gTofInfo.lastError, sizeof(gTofInfo.lastError), "VL53L1X init() failed");
            Serial.printf("[ERR] %s\n", gTofInfo.lastError);
            return false;
        }
        gVl53l1x.setDistanceMode(VL53L1X::Long);
        gVl53l1x.setMeasurementTimingBudget(50000); // 50 ms budget
        gVl53l1x.startContinuous(100);
        gTofInfo.initialized = true;
        Serial.println("[TOF] Initialization successful");
        Serial.printf("[TOF] Nominal maximum range: %.0f cm\n", gTofInfo.maxRangeCm);
        return true;
    }

    return false;
}

static float pushMedianSample(float valCm) {
    gMedianBuf[gMedianIdx] = valCm;
    gMedianIdx = (gMedianIdx + 1) % MEDIAN_WIN;
    if (gMedianCount < MEDIAN_WIN) gMedianCount++;

    float sorted[MEDIAN_WIN];
    for (size_t i = 0; i < gMedianCount; ++i) sorted[i] = gMedianBuf[i];
    for (size_t i = 1; i < gMedianCount; ++i) {
        float key = sorted[i];
        int j = (int)i - 1;
        while (j >= 0 && sorted[j] > key) {
            sorted[j + 1] = sorted[j];
            j--;
        }
        sorted[j + 1] = key;
    }
    return sorted[gMedianCount / 2];
}

static void updatePresenceWithHysteresis(bool valid, bool outOfRange, bool commErr, float distCm) {
    if (commErr) {
        gConsecCommErrors++;
        if (gConsecCommErrors >= 3) {
            gPresenceState = PRESENCE_ERROR;
            gTofInfo.initialized = false;
        }
        return;
    }
    gConsecCommErrors = 0;

    if (!valid && !outOfRange) {
        // Invalid reading must NOT automatically mean absence of presence
        if (!gHasValidReading) {
            gPresenceState = PRESENCE_WAITING;
        }
        return;
    }

    if (outOfRange || distCm > gPresenceOffCm) {
        gConsecFar++;
        gConsecNear = 0;
        if (gConsecFar >= 2 || !gHasValidReading) {
            gPresenceState = PRESENCE_NONE;
        }
    } else if (distCm <= gPresenceOnCm) {
        gConsecNear++;
        gConsecFar = 0;
        if (gConsecNear >= 2) {
            gPresenceState = PRESENCE_DETECTED;
        } else if (!gHasValidReading) {
            gPresenceState = PRESENCE_WAITING;
        }
    } else {
        // Hysteresis band (60..65 cm): preserve previous state
        gConsecNear = 0;
        gConsecFar  = 0;
        if (!gHasValidReading) {
            gPresenceState = PRESENCE_NONE;
        }
    }
}

TofMeasurement tofReadMeasurement() {
    TofMeasurement m = {};
    m.presence   = gPresenceState;
    m.statusText = "WAITING";

    if (!gTofInfo.initialized) {
        m.commError  = true;
        m.presence   = PRESENCE_ERROR;
        m.statusText = "SENSOR OFFLINE";
        return m;
    }

    if (gTofInfo.model == TOF_MODEL_VL53L0X) {
        uint16_t mm = gVl53l0x.readRangeContinuousMillimeters();
        bool timedOut = gVl53l0x.timeoutOccurred();

        // Check I2C presence if timeout or 65535
        if (timedOut || mm == 65535) {
            m.commError  = true;
            m.statusText = timedOut ? "TIMEOUT" : "I2C ERROR";
            snprintf(gTofInfo.lastError, sizeof(gTofInfo.lastError), "VL53L0X %s", m.statusText);
            Serial.printf("[WARN] VL53L0X read error: %s\n", m.statusText);
            updatePresenceWithHysteresis(false, false, true, 0.0f);
            m.presence = gPresenceState;
            return m;
        }

        m.rawMm = mm;
        // VL53L0X reports >= 8190 mm (or > 2100 mm) when target is out of range
        if (mm >= 8190 || mm > 2100) {
            m.valid      = false;
            m.outOfRange = true;
            m.filteredCm = gTofInfo.maxRangeCm;
            m.statusText = "OUT OF RANGE";
            updatePresenceWithHysteresis(false, true, false, gTofInfo.maxRangeCm);
            gHasValidReading = true;
            m.presence = gPresenceState;
            return m;
        }

        float cm = pushMedianSample(mm / 10.0f);
        gLastFilteredCm  = cm;
        gHasValidReading = true;
        m.valid          = true;
        m.filteredCm     = cm;
        m.statusText     = "VALID";
        updatePresenceWithHysteresis(true, false, false, cm);
        m.presence = gPresenceState;
        return m;
    }

    if (gTofInfo.model == TOF_MODEL_VL53L1X) {
        uint16_t mm = gVl53l1x.read(true);
        bool timedOut = gVl53l1x.timeoutOccurred();
        uint8_t st = (uint8_t)gVl53l1x.ranging_data.range_status;
        m.rangeStatus = st;

        if (timedOut) {
            m.commError  = true;
            m.statusText = "TIMEOUT";
            snprintf(gTofInfo.lastError, sizeof(gTofInfo.lastError), "VL53L1X I2C timeout");
            Serial.println("[WARN] VL53L1X read timeout");
            updatePresenceWithHysteresis(false, false, true, 0.0f);
            m.presence = gPresenceState;
            return m;
        }

        m.rawMm = mm;
        if (st == VL53L1X::RangeValid || st == VL53L1X::RangeValidMinRangeClipped) {
            float cm = pushMedianSample(mm / 10.0f);
            if (cm > gTofInfo.maxRangeCm) cm = gTofInfo.maxRangeCm;
            gLastFilteredCm  = cm;
            gHasValidReading = true;
            m.valid          = true;
            m.filteredCm     = cm;
            m.statusText     = "VALID";
            updatePresenceWithHysteresis(true, false, false, cm);
            m.presence = gPresenceState;
            return m;
        }

        if (st == VL53L1X::SignalFail || st == VL53L1X::OutOfBoundsFail || st == VL53L1X::WrapTargetFail) {
            m.valid      = false;
            m.outOfRange = true;
            m.filteredCm = gTofInfo.maxRangeCm;
            m.statusText = VL53L1X::rangeStatusToString(gVl53l1x.ranging_data.range_status);
            updatePresenceWithHysteresis(false, true, false, gTofInfo.maxRangeCm);
            gHasValidReading = true;
            m.presence = gPresenceState;
            return m;
        }

        // Other invalid status (sigma fail, phase fail, hardware fail): keep previous presence
        m.valid      = false;
        m.filteredCm = gLastFilteredCm;
        m.statusText = VL53L1X::rangeStatusToString(gVl53l1x.ranging_data.range_status);
        updatePresenceWithHysteresis(false, false, false, gLastFilteredCm);
        m.presence = gPresenceState;
        return m;
    }

    return m;
}

bool tofValidateFirstReading(TofMeasurement& outFirst) {
    for (int attempt = 0; attempt < 3; ++attempt) {
        outFirst = tofReadMeasurement();
        if (!outFirst.commError) {
            return true;
        }
        delay(80);
    }
    return false;
}

#endif // FIRMWARE_MODE_TOF
