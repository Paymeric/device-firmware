#include "MpuAdapter.h"
#include <WebServer.h>
#include <ArduinoJson.h>
#include <Adafruit_MPU6050.h>
#include <Adafruit_Sensor.h>
#include <Wire.h>
#include "../../core/WifiManage.h"

const int I2C_SDA_PIN = 8;
const int I2C_SCL_PIN = 9;

static WebServer server(80);
static Adafruit_MPU6050 mpu;
static bool isSensorReady = false;

static void handleGetMPU() {
  StaticJsonDocument<512> doc;
  doc["device_id"] = "mpu_sensor_01";

  if (!isSensorReady) {
    doc["status"] = "sensor_error";
    doc["message"] = "MPU6050 initialization failed";
  } else {
    sensors_event_t a, g, temp;
    mpu.getEvent(&a, &g, &temp);

    doc["status"] = "active";

    JsonObject accel = doc.createNestedObject("acceleration");
    accel["x"] = a.acceleration.x;
    accel["y"] = a.acceleration.y;
    accel["z"] = a.acceleration.z;
    accel["unit"] = "m/s^2";

    JsonObject rotation = doc.createNestedObject("rotation");
    rotation["x"] = g.gyro.x;
    rotation["y"] = g.gyro.y;
    rotation["z"] = g.gyro.z;
    rotation["unit"] = "rad/s";

    doc["temperature"] = temp.temperature;
    doc["temp_unit"] = "C";
  }

  String jsonResponse;
  serializeJson(doc, jsonResponse);
  server.send(200, "application/json", jsonResponse);
}

void setupMpu() {
  Serial.begin(115200);
  Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN);

  if (mpu.begin()) {
    mpu.setAccelerometerRange(MPU6050_RANGE_8_G);
    mpu.setGyroRange(MPU6050_RANGE_500_DEG);
    mpu.setFilterBandwidth(MPU6050_BAND_21_HZ);
    isSensorReady = true;
  }

  connectWifi();
  Serial.println("API Endpoint: http://" + getLocalIP() + "/api/mpu");

  server.on("/api/mpu", HTTP_GET, handleGetMPU);
  server.begin();
}

void loopMpu() {
  server.handleClient();
}
