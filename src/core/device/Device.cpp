#include <WiFi.h>
#include "Device.h"

static const char* ledNames[] = {"red", "green", "blue"};
static const int ledPins[] = {18, 19, 20};
static bool ledStates[] = {false, false, false};
static const int NB_LEDS = 3;

static bool active = true;
static int version = 0;

void initDevice() {
  for (int i = 0; i < NB_LEDS; i++) {
    pinMode(ledPins[i], OUTPUT);
    digitalWrite(ledPins[i], LOW);
  }
}

bool isActive() {
  return active;
}

void setActive(bool value) {
  active = value;
  version++;
  if (!active) {
    for (int i = 0; i < NB_LEDS; i++) {
      digitalWrite(ledPins[i], LOW);
      ledStates[i] = false;
    }
  }
}

String stateJson() {
  return String("{\"status\":\"") + (active ? "active" : "inactive") + "\"}";
}

String statusJson() {
  return String("{\"status\":\"") + (active ? "active" : "inactive") + "\",\"uptime\":" + String(millis() / 1000) + ",\"ip\":\"" + WiFi.localIP().toString() + "\"}";
}

LedResult setLed(String name, bool on) {
  if (on && !active) return LED_INACTIVE;

  name.trim();
  name.toLowerCase();

  bool found = false;
  for (int i = 0; i < NB_LEDS; i++) {
    if (name == "" || name == "all" || name == ledNames[i]) {
      digitalWrite(ledPins[i], on ? HIGH : LOW);
      ledStates[i] = on;
      found = true;
    }
  }
  if (found) version++;
  return found ? LED_OK : LED_UNKNOWN;
}

String ledsJson() {
  String json = "{\"leds\":[";
  for (int i = 0; i < NB_LEDS; i++) {
    if (i > 0) json += ",";
    json += "{\"name\":\"" + String(ledNames[i]) + "\",\"on\":" + (ledStates[i] ? "true" : "false") + "}";
  }
  json += "]}";
  return json;
}

int stateVersion() {
  return version;
}
