#include <Wire.h>
#include "Mpu6050.h"

#define MPU_ADDR 0x68

bool initMpu() {
  Wire.beginTransmission(MPU_ADDR);
  Wire.write(0x6B);
  Wire.write(0);
  return Wire.endTransmission() == 0;
}

static int16_t read16() {
  int16_t value = Wire.read() << 8;
  value |= Wire.read();
  return value;
}

bool accelJson(String &json) {
  Wire.beginTransmission(MPU_ADDR);
  Wire.write(0x3B);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(MPU_ADDR, 14) != 14) return false;

  float ax = read16() / 16384.0;
  float ay = read16() / 16384.0;
  float az = read16() / 16384.0;
  float temp = read16() / 340.0 + 36.53;
  float gx = read16() / 131.0;
  float gy = read16() / 131.0;
  float gz = read16() / 131.0;

  json = "{\"accel\":{\"x\":" + String(ax, 2) + ",\"y\":" + String(ay, 2) + ",\"z\":" + String(az, 2) + "},";
  json += "\"gyro\":{\"x\":" + String(gx, 1) + ",\"y\":" + String(gy, 1) + ",\"z\":" + String(gz, 1) + "},";
  json += "\"temp\":" + String(temp, 1) + "}";
  return true;
}
