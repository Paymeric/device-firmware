#include <WiFi.h>
#include <Wire.h>

#include "src/config.h"
#include "src/core/wifi/WifiManage.h"
#include "src/core/device/Device.h"
#include "src/core/http/HttpManage.h"
#include "src/core/coap/CoapManage.h"
#include "src/core/mqtt/MqttManage.h"
#include "src/sensors/accelerometer/Mpu6050.h"

void setup() {
  Serial.begin(115200);

  initDevice();

  Wire.begin(SDA_PIN, SCL_PIN);
  if (!initMpu()) {
    Serial.println("[MPU] not found");
  }

  connectWifi(WIFI_SSID, WIFI_PASSWORD);
  WiFi.setSleep(WIFI_POWER_SAVE);
  setupHttpServer();
  setupCoap();
  setupMqtt();
}

void loop() {
  handleHttpClient();
  handleCoap();
  handleMqtt();
}
