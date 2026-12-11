#ifndef CONFIG_H
#define CONFIG_H

#define WIFI_SSID "Galaxy"
#define WIFI_PASSWORD "23456789"
#define WIFI_POWER_SAVE true

#define SDA_PIN 23
#define SCL_PIN 22

#define MQTT_BROKER "broker.hivemq.com"
#define MQTT_PORT 1883
#define MQTT_CLIENT_ID "esp32-aymeric"
#define MQTT_TOPIC "llmthings/aymeric"
#define MQTT_PERIOD_MS 5000

#endif
