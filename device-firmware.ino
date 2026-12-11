#include <Wire.h>

#include "src/config.h"
#include "src/core/wifi/WifiManage.h"
#include "src/core/device/Device.h"
#include "src/core/http/HttpManage.h"
#include "src/sensors/accelerometer/Mpu6050.h"

void setup() {
  Serial.begin(115200);

  initDevice();

  Wire.begin(SDA_PIN, SCL_PIN);
  if (!initMpu()) {
    Serial.println("[MPU] not found");
  }

  connectWifi(WIFI_SSID, WIFI_PASSWORD);
  setupHttpServer();
}

void loop() {
  handleHttpClient();
}
