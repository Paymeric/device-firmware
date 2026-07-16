# Device Firmware
## Overview

Firmware for a small network of ESP32 sensor nodes (cam, mpu, etc) that each expose their readings over a local HTTP/JSON API. All nodes share a common `core/` layer for WiFi connection and light-sleep power management, so each sensor's adapter only needs to implement its own hardware read and HTTP routes. Our goal is to seperate our IoT devices into one single subnet network while the deployment & management of higher layer in the other subnet in order to achieve the security, with the details in our [research article](https://plmlatex.math.cnrs.fr/project/6a2d62cd82163cfd61b693c7).

![Figure 1: Topology Overview](docs/architecture/topology.png)
*Figure 1: Network Partition in IoT Device Management with GPU Deployment View.*

---

## Project Structure

```
device-firmware/
├── core/
│   ├── WifiManage.h/.cpp    # WiFi connection used by every node
│   └── SleepManage.h/.cpp   # Device sleep management
├── sensors/
    ├── cam/                 # CameraService (hardware) with HttpAdapter (routes)
    ├── ecg/                 # Heart beat services
    ├── mpu/                 # Motion examination services
    ├── swagger.json         # Combined all APIs for each device
    └── README.md            # Details of current IoT sensors implementation
└── docs/                    # Architecture (topo) & notes
```

---

## Quick Setup

### Prerequisites
```bash
# ESP32 board package (Arduino IDE Boards Manager, or arduino-cli)
arduino-cli core install esp32:esp32

# Libraries used by the sensor nodes
arduino-cli lib install "ArduinoJson"
arduino-cli lib install "Adafruit MPU6050"
arduino-cli lib install "Adafruit Unified Sensor"
```

> [!IMPORTANT]
> Some tools and API are under the development in the devices (varying the version):
> - Set your network credentials once in `core/WifiManage.cpp` (`WIFI_SSID` / `WIFI_PASSWORD`) — every node calls the shared `connectWifi()`, so there's nothing to configure per sensor.
> - `WebServer` and `esp_camera` ship with the ESP32 board package; `ArduinoJson`, `Adafruit_MPU6050`, and `Adafruit_Sensor` must be installed separately (see Prerequisites above).
> - Full REST API reference for every node: [sensors/swagger.json](sensors/swagger.json). Per-node usage examples: [sensors/README.md](sensors/README.md).
---

## References

### Code implementation ressources (Additional)
### Hardware configuration
1. ESP32 CAM: [esp32cam.html/docs](https://hieromon.github.io/AutoConnect/esp32cam.html)
2. ESP3 CAM-MB-USB: [esp32camusb.com/docs](https://randomnerdtutorials.com/upload-code-esp32-cam-mb-usb/)
3. ESP32 CAM Video Streaming: [esp32camfunctionality.com/docs](https://lastminuteengineers.com/getting-started-with-esp32-cam/)

#### Real-time Database (Future work)
4. InfluxDB: [influx-iot-dev-guide](https://influxdata.github.io/iot-dev-guide/iot-center.html)
5. REST API with InfluxDB: [iot-api-python](https://github.com/influxdata/iot-api-python)