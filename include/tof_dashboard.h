#ifndef TOF_DASHBOARD_H
#define TOF_DASHBOARD_H

#include <Arduino.h>
#include "tof_sensor.h"

enum TofBootStepStatus : uint8_t {
    STEP_PENDING = 0,
    STEP_RUNNING,
    STEP_OK,
    STEP_WARN,
    STEP_FAIL
};

void tofDisplayInit();
void tofDisplaySetRotation(uint8_t rot);
void tofDisplayToggleBgr();
void tofDisplayToggleInvert();

// Boot / splash screen with 8 real steps
void tofDrawBootScreen();
void tofUpdateBootStep(uint8_t stepIdx, TofBootStepStatus status, const char* detail = nullptr);

// Full dashboard static frame + flicker-free incremental updates
void tofDrawDashboardStatic();
void tofUpdateDashboardHeader(const char* modelName, TofPresenceState state, bool reconnecting);
void tofUpdateDashboardGauge(float displayCm, float maxRangeCm, bool hasValue, bool outOfRange,
                             TofPresenceState state, bool reconnecting);
void tofUpdateDashboardPresence(TofPresenceState state, bool reconnecting, const char* detail);
void tofUpdateDashboardThreshold(float thresholdCm);

#endif // TOF_DASHBOARD_H
