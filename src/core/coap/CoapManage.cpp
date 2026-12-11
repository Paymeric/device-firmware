#include <WiFi.h>
#include <WiFiUdp.h>
#include <coap-simple.h>
#include "CoapManage.h"
#include "../device/Device.h"
#include "../../sensors/accelerometer/Mpu6050.h"

static WiFiUDP udp;
static Coap coap(udp, 512);

static void reply(CoapPacket &packet, IPAddress ip, int port, COAP_RESPONSE_CODE code, String json) {
  coap.sendResponse(ip, port, packet.messageid, json.c_str(), json.length(), code, COAP_APPLICATION_JSON, packet.token, packet.tokenlen);
}

static String payloadOf(CoapPacket &packet) {
  String text;
  for (size_t i = 0; i < packet.payloadlen; i++) text += (char)packet.payload[i];
  return text;
}

static void onStatus(CoapPacket &packet, IPAddress ip, int port) {
  reply(packet, ip, port, COAP_CONTENT, statusJson());
}

static void onSleep(CoapPacket &packet, IPAddress ip, int port) {
  if (packet.code == COAP_POST) setActive(false);
  reply(packet, ip, port, COAP_CONTENT, stateJson());
}

static void onWakeup(CoapPacket &packet, IPAddress ip, int port) {
  if (packet.code == COAP_POST) setActive(true);
  reply(packet, ip, port, COAP_CONTENT, stateJson());
}

static void changeLed(CoapPacket &packet, IPAddress ip, int port, bool on) {
  LedResult result = setLed(payloadOf(packet), on);
  if (result == LED_INACTIVE) reply(packet, ip, port, COAP_SERVICE_UNAVAILABLE, "{\"error\":\"device is inactive\"}");
  else if (result == LED_UNKNOWN) reply(packet, ip, port, COAP_BAD_REQUEST, "{\"error\":\"unknown led\"}");
  else reply(packet, ip, port, COAP_CHANGED, ledsJson());
}

static void onLedOn(CoapPacket &packet, IPAddress ip, int port) { changeLed(packet, ip, port, true); }
static void onLedOff(CoapPacket &packet, IPAddress ip, int port) { changeLed(packet, ip, port, false); }

static void onLedStatus(CoapPacket &packet, IPAddress ip, int port) {
  reply(packet, ip, port, COAP_CONTENT, ledsJson());
}

static void onAccelerometer(CoapPacket &packet, IPAddress ip, int port) {
  String json;
  if (!isActive()) reply(packet, ip, port, COAP_SERVICE_UNAVAILABLE, "{\"error\":\"device is inactive\"}");
  else if (!accelJson(json)) reply(packet, ip, port, COAP_SERVICE_UNAVAILABLE, "{\"error\":\"sensor not responding\"}");
  else reply(packet, ip, port, COAP_CONTENT, json);
}

void setupCoap() {
  coap.server(onStatus, "core/status");
  coap.server(onSleep, "core/sleep");
  coap.server(onWakeup, "core/wakeup");
  coap.server(onLedOn, "led/on");
  coap.server(onLedOff, "led/off");
  coap.server(onLedStatus, "led/status");
  coap.server(onAccelerometer, "sensors/accelerometer");
  coap.start();
  Serial.println("[CoAP] listening on port 5683");
}

void handleCoap() {
  coap.loop();
}
