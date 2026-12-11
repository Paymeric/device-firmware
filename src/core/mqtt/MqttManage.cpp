#include <WiFi.h>
#include <PubSubClient.h>
#include "MqttManage.h"
#include "../../config.h"
#include "../device/Device.h"
#include "../../sensors/accelerometer/Mpu6050.h"

static WiFiClient wifiClient;
static PubSubClient mqtt(wifiClient);

static unsigned long lastTry = 0;
static bool firstTry = true;
static unsigned long lastPublish = 0;
static int lastVersion = -1;

static String topic(const char* name) {
  return String(MQTT_TOPIC) + "/" + name;
}

static void publish(const char* name, String payload, bool retained) {
  mqtt.publish(topic(name).c_str(), payload.c_str(), retained);
}

static void publishState() {
  publish("status", stateJson(), true);
  publish("leds", ledsJson(), true);
  lastVersion = stateVersion();
}

static void onMessage(char* t, byte* payload, unsigned int length) {
  String command;
  for (unsigned int i = 0; i < length; i++) command += (char)payload[i];
  command.trim();

  LedResult result = LED_OK;
  if (command == "sleep") setActive(false);
  else if (command == "wakeup") setActive(true);
  else if (command.startsWith("led on")) result = setLed(command.substring(6), true);
  else if (command.startsWith("led off")) result = setLed(command.substring(7), false);

  if (result == LED_INACTIVE) publish("error", "{\"error\":\"device is inactive\"}", false);
  if (result == LED_UNKNOWN) publish("error", "{\"error\":\"unknown led\"}", false);
  publishState();
}

static void reconnect() {
  if (mqtt.connected() || (!firstTry && millis() - lastTry < 5000)) return;
  firstTry = false;
  lastTry = millis();
  Serial.println("[MQTT] connecting to " MQTT_BROKER "...");
  if (mqtt.connect(MQTT_CLIENT_ID)) {
    mqtt.subscribe(topic("cmd").c_str());
    publishState();
    Serial.println("[MQTT] connected to " MQTT_BROKER);
  } else {
    Serial.print("[MQTT] failed, state = ");
    Serial.println(mqtt.state());
  }
}

void setupMqtt() {
  mqtt.setServer(MQTT_BROKER, MQTT_PORT);
  mqtt.setCallback(onMessage);
  mqtt.setBufferSize(512);
  mqtt.setSocketTimeout(10);
}

void handleMqtt() {
  reconnect();
  if (!mqtt.connected()) return;
  mqtt.loop();

  if (stateVersion() != lastVersion) publishState();

  if (isActive() && millis() - lastPublish > MQTT_PERIOD_MS) {
    lastPublish = millis();
    String json;
    if (accelJson(json)) publish("accelerometer", json, false);
  }
}
