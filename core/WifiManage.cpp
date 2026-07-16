#include <WiFi.h>
#include "WifiManage.h"

static const char* WIFI_SSID = "YOUR_WIFI_SSID";
static const char* WIFI_PASSWORD = "YOUR_WIFI_PASS";

void connectWifi() {
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("[WiFi] Connecting");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\n[WiFi] Connected — IP: " + WiFi.localIP().toString());
}

String getLocalIP() {
  return WiFi.localIP().toString();
}

int getRssi() {
  return WiFi.RSSI();
}
