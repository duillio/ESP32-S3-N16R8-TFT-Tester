#ifndef TOUCH_TESTS_H
#define TOUCH_TESTS_H

#include <Arduino.h>

struct TouchCalibration {
    bool valid;
    int16_t xMin;
    int16_t xMax;
    int16_t yMin;
    int16_t yMax;
};

bool initTouchController();
bool probeTouchPresence();
void loadTouchCalibration();
void saveTouchCalibration(const TouchCalibration& cal);
void runTouchCalibration();
void runInteractiveTouchTest(uint32_t durationMs = 20000);

#endif // TOUCH_TESTS_H
