#include <Arduino.h>
#include "hardware_config.h"
#include "firmware_config.h"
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

    // Test 02: Solid Colors
    runTest02SolidColors();
    if (!gDiagState.autoLoopEnabled) return;

    // Test 03: Color Bars
    runTest03ColorBars();
    if (responsiveDelay(TEST_SCREEN_DWELL_MS) || !gDiagState.autoLoopEnabled) return;

    // Test 04: Texts & System Specs
    runTest04TextInfo();
    if (responsiveDelay(TEST_SCREEN_DWELL_MS) || !gDiagState.autoLoopEnabled) return;

    // Test 05: Geometric Shapes & Gradients
    runTest05GeometricShapes();
    if (responsiveDelay(TEST_SCREEN_DWELL_MS) || !gDiagState.autoLoopEnabled) return;

    // Test 06: Rotation (0, 90, 180, 270)
    runTest06Rotation();
    if (!gDiagState.autoLoopEnabled) return;

    // Test 07: Dead/Stuck Pixel Visual Inspection
    runTest07DeadPixels();
    if (!gDiagState.autoLoopEnabled) return;

    // Test 08: Animation & Performance Benchmark
    runTest08AnimationBenchmark();
    if (!gDiagState.autoLoopEnabled) return;

    // Test 09: Diagnostic Dashboard
    runTest09Dashboard();
    if (!gDiagState.autoLoopEnabled) return;

#if ENABLE_FULL_DIAGNOSTIC
    // Optional peripheral status check in Full Diagnostic profile
    runMicroSdDiagnostic(true);
    if (responsiveDelay(3000) || !gDiagState.autoLoopEnabled) return;
#endif
}
