#ifndef HARDWARE_DIAGNOSTICS_H
#define HARDWARE_DIAGNOSTICS_H

#include <Arduino.h>
#include <SPI.h>

extern SPIClass& gTftSpi;

void deselectAllSpiChipSelects();
void initSharedSpiBus();
void performDisplayHardwareReset();
void printSystemInfo();
void printPinMapping();
void probeControllerRegisters();
void sendAlternativeInitSequence();
const char* getDriverName();
uint32_t getDetectedFlashMB();
uint32_t getDetectedPsramMB();

#endif // HARDWARE_DIAGNOSTICS_H
