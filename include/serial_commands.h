#ifndef SERIAL_COMMANDS_H
#define SERIAL_COMMANDS_H

#include <Arduino.h>

void initSerialMonitor();
bool processSerialCommands();
void printSerialHelp();

#endif // SERIAL_COMMANDS_H
