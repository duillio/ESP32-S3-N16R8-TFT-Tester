#ifndef TOF_SENSOR_H
#define TOF_SENSOR_H

#include <Arduino.h>

// Mandatory I2C pinout for VL53L0X / VL53L1X (3.3 V logic)
#define TOF_I2C_SDA_PIN   1
#define TOF_I2C_SCL_PIN   2
#define TOF_I2C_ADDRESS   0x29
#define TOF_I2C_FREQ_HZ   100000

// Presence detection hysteresis thresholds (cm)
#define TOF_PRESENCE_ON_CM   60.0f
#define TOF_PRESENCE_OFF_CM  65.0f

enum TofSensorModel : uint8_t {
    TOF_MODEL_NONE = 0,
    TOF_MODEL_VL53L0X,
    TOF_MODEL_VL53L1X,
    TOF_MODEL_INCOMPATIBLE
};

enum TofPresenceState : uint8_t {
    PRESENCE_WAITING = 0,
    PRESENCE_NONE,
    PRESENCE_DETECTED,
    PRESENCE_ERROR
};

struct TofSensorInfo {
    TofSensorModel model;
    bool           deviceFoundAt0x29;
    bool           initialized;
    uint8_t        i2cDeviceCount;
    uint8_t        regL0xModelId;    // 0xC0 (expected 0xEE for VL53L0X)
    uint8_t        regL0xRevId;      // 0xC2 (expected 0x10 for VL53L0X)
    uint16_t       regL1xModelWord;  // 0x010F..0x0110 (expected 0xEACC for VL53L1X)
    float          maxRangeCm;       // 200.0 for VL53L0X, 400.0 for VL53L1X
    char           modelName[20];
    char           lastError[64];
};

struct TofMeasurement {
    bool             valid;
    bool             outOfRange;
    bool             commError;
    uint16_t         rawMm;
    float            filteredCm;
    uint8_t          rangeStatus;
    TofPresenceState presence;
    const char*      statusText;
};

extern TofSensorInfo gTofInfo;

void tofInitI2cBus();
bool tofScanI2cBus();
TofSensorModel tofIdentifyModel();
bool tofLoadAndInitDriver();
bool tofValidateFirstReading(TofMeasurement& outFirst);
TofMeasurement tofReadMeasurement();
void tofResetFilterAndPresence();
void tofSetPresenceThreshold(float onCm);
float tofGetPresenceThreshold();

#endif // TOF_SENSOR_H
