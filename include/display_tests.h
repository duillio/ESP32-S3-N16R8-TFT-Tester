#ifndef DISPLAY_TESTS_H
#define DISPLAY_TESTS_H

#include <Arduino.h>
#include <Adafruit_GFX.h>

Adafruit_GFX* getDisplayGfx();

bool initDisplayController(bool altSequence = false);
void setDisplaySpiFrequency(uint32_t freqHz);
void setDisplayInvert(bool inverted);
void setDisplayBgrMode(bool bgr);
void setDisplayRotation(uint8_t rot);

// Individual test screens (Tests 01 - 09)
void runTest01Initialization();
void runTest02SolidColors();
void runTest03ColorBars();
void runTest04TextInfo();
void runTest05GeometricShapes();
void runTest06Rotation();
void runTest07DeadPixels();
void runTest08AnimationBenchmark();
void runTest09Dashboard();

// Direct utility screens for interactive serial commands
void showSolidColorScreen(uint16_t color, const char* name, uint16_t textColor);
void showRgbQuickTest();
void showGradientScreen();
void showDriverInfoScreen();

// Non-blocking delay helper that keeps serial commands responsive
bool responsiveDelay(uint32_t ms);

#endif // DISPLAY_TESTS_H
