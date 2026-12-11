#ifndef DEVICE_H
#define DEVICE_H

#include <Arduino.h>

enum LedResult { LED_OK, LED_UNKNOWN, LED_INACTIVE };

void initDevice();

bool isActive();
void setActive(bool value);
String stateJson();
String statusJson();

LedResult setLed(String name, bool on);
String ledsJson();

int stateVersion();

#endif
