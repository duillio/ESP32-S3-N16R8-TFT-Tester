#include <Arduino.h>
#include "hardware_config.h"
#include "firmware_config.h"

#if defined(FIRMWARE_MODE_CAMERA_DIAG) && FIRMWARE_MODE_CAMERA_DIAG
void cameraDiagSetup();
void cameraDiagLoop();

void setup() { cameraDiagSetup(); }
void loop()  { cameraDiagLoop();  }

#elif defined(FIRMWARE_MODE_CAMERA_TFT) && FIRMWARE_MODE_CAMERA_TFT
void cameraTftLiveSetup();
void cameraTftLiveLoop();

void setup() { cameraTftLiveSetup(); }
void loop()  { cameraTftLiveLoop();  }

#elif defined(FIRMWARE_MODE_CAMERA_WIFI) && FIRMWARE_MODE_CAMERA_WIFI
void cameraWifiSetup();
void cameraWifiLoop();

void setup() { cameraWifiSetup(); }
void loop()  { cameraWifiLoop();  }

#elif defined(FIRMWARE_MODE_TOF) && FIRMWARE_MODE_TOF
void tofModeSetup();
void tofModeLoop();

void setup() { tofModeSetup(); }
void loop()  { tofModeLoop();  }

#elif defined(FIRMWARE_MODE_TOF_SMILEY) && FIRMWARE_MODE_TOF_SMILEY
void tofSmileySetup();
void tofSmileyLoop();

void setup() { tofSmileySetup(); }
void loop()  { tofSmileyLoop();  }

#elif defined(FIRMWARE_MODE_MARK1_VOICE) && FIRMWARE_MODE_MARK1_VOICE
void mark1Setup();
void mark1Loop();

void setup() { mark1Setup(); }
void loop()  { mark1Loop();  }

#else
// Default mode: TFT Diagnostic Suite (original 5 profiles, pinout preserved)
#include "hardware_diagnostics.h"
#include "display_tests.h"
#include "serial_commands.h"
#include "touch_tests.h"
#include "sd_tests.h"

void setup() {
    initSerialMonitor();

    // Ensure all shared SPI Chip Selects are de-asserted before anything starts
    deselectAllSpiChipSelects();

    // Test 01: Hardware identification, explicit SPI init, hardware reset & controller init
    runTest01Initialization();

#if ENABLE_FULL_DIAGNOSTIC
    Serial.println("[FULL] Full Diagnostic profile active: probing optional Touch & microSD...");
    probeTouchPresence();
    runMicroSdDiagnostic(false);
#endif

    responsiveDelay(2500);
}

void loop() {
    if (processSerialCommands()) {
        return;
    }

    if (!gDiagState.autoLoopEnabled) {
        delay(20);
        return;
    }

    gDiagState.cycleCount++;
    Serial.printf("\n[LOOP] === Starting Diagnostic Cycle #%lu ===\n",
                  (unsigned long)gDiagState.cycleCount);

    runTest02SolidColors();
    if (!gDiagState.autoLoopEnabled) return;

    runTest03ColorBars();
    if (responsiveDelay(TEST_SCREEN_DWELL_MS) || !gDiagState.autoLoopEnabled) return;

    runTest04TextInfo();
    if (responsiveDelay(TEST_SCREEN_DWELL_MS) || !gDiagState.autoLoopEnabled) return;

    runTest05GeometricShapes();
    if (responsiveDelay(TEST_SCREEN_DWELL_MS) || !gDiagState.autoLoopEnabled) return;

    runTest06Rotation();
    if (!gDiagState.autoLoopEnabled) return;

    runTest07DeadPixels();
    if (!gDiagState.autoLoopEnabled) return;

    runTest08AnimationBenchmark();
    if (!gDiagState.autoLoopEnabled) return;

    runTest09Dashboard();
    if (!gDiagState.autoLoopEnabled) return;

#if ENABLE_FULL_DIAGNOSTIC
    runMicroSdDiagnostic(true);
    if (responsiveDelay(3000) || !gDiagState.autoLoopEnabled) return;
#endif
}
#endif
