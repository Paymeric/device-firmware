# Sensors

Three ESP32 sensor nodes are implemented so far. Each is a standalone device with its own WiFi connection (via `core/WifiManage`) and its own IP.

| Node | Folder | Endpoint(s) |
|---|---|---|
| ECG (AD8232) | [ecg](ecg) | `GET /api/ecg` |
| MPU6050 | [mpu](mpu) | `GET /api/mpu` |
| ESP32-CAM | [cam](cam) | `/capabilities`, `/health`, `/camera`, `/camera/stream`, `/wake`, `/sleep`, `/activate_service`, `/set_neighbor` |

> [!NOTE]
> See [swagger.json](swagger.json) for the full combined API spec, or each node's own folder for a device-specific README with worked examples.

### 1. Get API Endpoint
Flash the relevant sketch to the ESP32 via Arduino IDE, open Serial Monitor at 115200 baud. On connect it prints the local IP and API endpoint.

```text
[WiFi] Connecting......
[WiFi] Connected — IP: 192.168.1.100
API Endpoint: http://192.168.1.100/api/mpu
```

### 2. Fetch Data from API
```python
import requests

response = requests.get("http://192.168.1.100/api/mpu")
data = response.json()
print(data)
```

### 3. Expected Response
Every node returns standard JSON except `/camera` (raw JPEG) and `/camera/stream` (MJPEG). See [swagger.json](swagger.json) for per-endpoint schemas and examples.

### 4. Write Data to InfluxDB (future work)
Sample Python code to package the data and save it to InfluxDB:

```python
import os
from dotenv import load_dotenv
from influxdb_client import InfluxDBClient, Point
from influxdb_client.client.write_api import SYNCHRONOUS

load_dotenv()

INFLUX_URL = os.getenv("INFLUXDB_URL")
INFLUX_TOKEN = os.getenv("INFLUXDB_TOKEN")
INFLUX_ORG = os.getenv("INFLUXDB_ORG")
INFLUX_BUCKET = os.getenv("INFLUXDB_BUCKET")

client = InfluxDBClient(url=INFLUX_URL, token=INFLUX_TOKEN, org=INFLUX_ORG)
write_api = client.write_api(write_options=SYNCHRONOUS)

point = Point("medical_reading") \
    .tag("device_id", "mpu_sensor_01") \
    .field("accel_x", 0.12) \
    .field("accel_y", -0.05) \
    .field("accel_z", 9.81) \
    .field("temperature", 28.5)

write_api.write(bucket=INFLUX_BUCKET, org=INFLUX_ORG, record=point)
```
