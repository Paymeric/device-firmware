#include <WebServer.h>
#include "HttpManage.h"
#include "../device/Device.h"
#include "../../sensors/accelerometer/Mpu6050.h"

static WebServer server(80);

struct Route {
  const char* method;
  const char* path;
  const char* description;
  const char* params;
};

static Route routes[20];
static int nbRoutes = 0;

static void addRoute(HTTPMethod method, const char* path, void (*handler)(), const char* description, const char* params = "[]") {
  server.on(path, method, handler);
  if (nbRoutes < 20) {
    routes[nbRoutes].method = (method == HTTP_POST) ? "POST" : "GET";
    routes[nbRoutes].path = path;
    routes[nbRoutes].description = description;
    routes[nbRoutes].params = params;
    nbRoutes++;
  }
}

static void sendJson(int code, String json) {
  server.send(code, "application/json", json);
}

static void handleGetSleep() { sendJson(200, stateJson()); }
static void handlePostSleep() {
  setActive(false);
  sendJson(200, stateJson());
}

static void handleGetWakeup() { sendJson(200, stateJson()); }
static void handlePostWakeup() {
  setActive(true);
  sendJson(200, stateJson());
}

static void handleGetStatus() { sendJson(200, statusJson()); }

static void changeLed(bool on) {
  LedResult result = setLed(server.arg("name"), on);
  if (result == LED_INACTIVE) sendJson(503, "{\"error\":\"device is inactive\"}");
  else if (result == LED_UNKNOWN) sendJson(400, "{\"error\":\"unknown led\"}");
  else sendJson(200, ledsJson());
}

static void handleLedOn() { changeLed(true); }
static void handleLedOff() { changeLed(false); }
static void handleLedStatus() { sendJson(200, ledsJson()); }

static void handleAccelerometer() {
  String json;
  if (!isActive()) sendJson(503, "{\"error\":\"device is inactive\"}");
  else if (!accelJson(json)) sendJson(503, "{\"error\":\"sensor not responding\"}");
  else sendJson(200, json);
}

static void handleApi() {
  String json = "{\"services\":[";
  for (int i = 0; i < nbRoutes; i++) {
    if (i > 0) json += ",";
    json += "{\"method\":\"" + String(routes[i].method) + "\",";
    json += "\"path\":\"" + String(routes[i].path) + "\",";
    json += "\"description\":\"" + String(routes[i].description) + "\",";
    json += "\"params\":" + String(routes[i].params) + "}";
  }
  json += "]}";
  sendJson(200, json);
}

static const char* LED_PARAMS = "[{\"name\":\"name\",\"type\":\"string\",\"required\":false,\"description\":\"red, green or blue (all leds if empty)\"}]";

void setupHttpServer() {
  addRoute(HTTP_GET, "/api/core/status", handleGetStatus, "Get the device status, uptime and ip");
  addRoute(HTTP_GET, "/api/core/sleep", handleGetSleep, "Get the device status");
  addRoute(HTTP_POST, "/api/core/sleep", handlePostSleep, "Put the device in sleep mode (leds off, sensors disabled)");
  addRoute(HTTP_GET, "/api/core/wakeup", handleGetWakeup, "Get the device status");
  addRoute(HTTP_POST, "/api/core/wakeup", handlePostWakeup, "Wake up the device");
  addRoute(HTTP_POST, "/api/led/on", handleLedOn, "Turn on a led", LED_PARAMS);
  addRoute(HTTP_POST, "/api/led/off", handleLedOff, "Turn off a led", LED_PARAMS);
  addRoute(HTTP_GET, "/api/led/status", handleLedStatus, "Get the state of all the leds");
  addRoute(HTTP_GET, "/api/sensors/accelerometer", handleAccelerometer, "Read the MPU6050: acceleration in g (z is about 1 when flat), gyro in deg/s and chip temperature in C");
  server.on("/api", HTTP_GET, handleApi);
  server.begin();
}

void handleHttpClient() {
  server.handleClient();
}
