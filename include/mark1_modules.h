#ifndef MARK1_MODULES_H
#define MARK1_MODULES_H

#include "mark1_config.h"

// ---- ConfigurationManager (NVS / Preferences) ----
extern Mark1Config gM1Cfg;
void m1ConfigLoad();
void m1ConfigSave();
void m1ConfigSaveWifi(const char* ssid, const char* pass);

// ---- DisplayManager & SmileyAnimationManager ----
void m1DisplayInit();
void m1DisplaySetRotation(uint8_t rot);
void m1DisplayToggleBgr();
void m1DisplayToggleInvert();
void m1SmileySetState(Mark1State st, const char* speechText = nullptr);
void m1SmileySetMouthLevel(uint8_t level0to4);
void m1SmileyTick(bool wifiConnected, bool sensorReady);
Mark1State m1GetRobotState();
const char* m1StateToStr(Mark1State st);

// ---- ToFSensorManager ----
extern Mark1SensorSnapshot gM1Sensor;
bool m1TofInit();
void m1TofTick();
bool m1TofConsumeAutoGreetTrigger();

#include <Client.h>

// ---- AudioManager (ESP_I2S -> MAX98357A) ----
bool m1AudioInit();
bool m1AudioIsPlaying();
void m1AudioStop();
void m1AudioSetVolume(uint8_t vol0to100);
bool m1AudioPlayTestChime();
bool m1AudioStreamWavFromClient(Client* stream, int contentLength, void (*serviceCb)());

// ---- TTSManager (Queue + History + HTTP Streaming) ----
bool m1TtsEnqueue(const char* text, const char* voiceOverride = nullptr, int volOverride = -1);
void m1TtsStopAll();
void m1TtsTick(void (*serviceCb)());
const char* m1TtsGetStatus();
size_t m1TtsGetHistoryCount();
const char* m1TtsGetHistoryItem(size_t idx);

// ---- WiFiManager & WebServerManager ----
void m1WifiInit();
void m1WifiTick();
bool m1WifiIsConnected();
String m1WifiGetIp();
int m1WifiGetRssi();
void m1WebInit();
void m1WebHandleClient();

#endif // MARK1_MODULES_H
