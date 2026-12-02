#ifndef CAMERA_MANAGER_H
#define CAMERA_MANAGER_H

#include <Arduino.h>
#include <esp_camera.h>

struct CameraInfo {
    bool        initialized;
    uint16_t    pid;
    uint8_t     ver;
    uint8_t     midl;
    uint8_t     midh;
    char        modelName[24];
    char        lastError[96];
    pixformat_t pixelFormat;
    framesize_t frameSize;
    uint32_t    xclkHz;
    uint8_t     fbCount;
};

struct FrameValidation {
    bool     valid;
    bool     allBlack;
    bool     allWhite;
    bool     corruptSize;
    uint32_t byteLength;
    uint32_t captureMs;
    uint16_t sampleMin;
    uint16_t sampleMax;
    uint32_t uniqueSamples;
};

extern CameraInfo gCamInfo;

bool initOv5640Camera(pixformat_t format, framesize_t frameSize, uint8_t fbCount, uint32_t xclkHz);
void deinitOv5640Camera();
const char* identifySensorModel(uint16_t pid);
void printCameraPinMapping();
void printCameraStatus();
FrameValidation validateCapturedFrame(const camera_fb_t* fb, uint32_t captureMs);

// Sensor image controls
bool setCamHMirror(bool enable);
bool setCamVFlip(bool enable);
bool setCamBrightness(int level);
bool setCamContrast(int level);
bool setCamSaturation(int level);
bool setCamAutoExposure(bool enable);
bool setCamAutoWhiteBalance(bool enable);
bool triggerOv5640AutofocusProbe();

#endif // CAMERA_MANAGER_H
