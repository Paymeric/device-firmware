import os
import random
import socket
import statistics
import sys
import threading
import time

ESP32_IP = os.environ.get("ESP32_IP", "10.129.56.143")
N = int(os.environ.get("BENCH_N", "30"))
LABEL = os.environ.get("BENCH_LABEL", "veille Wi-Fi active")
MQTT_BROKER = os.environ.get("MQTT_BROKER", "broker.hivemq.com")
MQTT_TOPIC = os.environ.get("MQTT_TOPIC", "llmthings/aymeric")

# Energy model: ESP32-C6-WROOM-1 datasheet, 3.3 V, table 6-4 (Wi-Fi active mode)
VOLTAGE = 3.3
I_TX = 0.316        # A, transmitting (802.11g 54 Mbps)
I_RX = 0.078        # A, radio on, receiving / listening
PHY_RATE = 54e6     # bit/s
MAC_OVERHEAD = 34   # bytes added by Wi-Fi to every frame

# frames sent / received by the ESP for one request, and IP + transport header size
FRAMES = {
    "http": {"tx": 4, "rx": 5, "header": 40},   # TCP: handshake, request, response, close
    "coap": {"tx": 1, "rx": 1, "header": 28},   # UDP: one datagram each way
    "mqtt": {"tx": 3, "rx": 2, "header": 40},   # TCP already open: command in, status + leds out, acks
}

TESTS = {
    "read":  {"http": ("GET", "/api/led/status", b""), "coap": ("GET", "led/status", b""), "mqtt": ("PUB", "leds", b"")},
    "write": {"http": ("POST", "/api/led/on?name=red", b""), "coap": ("POST", "led/on", b"red"), "mqtt": ("PUB", "led on red", b"")},
}


def http(method, path, payload):
    request = (f"{method} {path} HTTP/1.1\r\nHost: {ESP32_IP}\r\n"
               f"Connection: close\r\nContent-Length: 0\r\n\r\n").encode()
    start = time.perf_counter()
    with socket.create_connection((ESP32_IP, 80), timeout=5) as s:
        s.sendall(request)
        response = b""
        while chunk := s.recv(4096):
            response += chunk
    return time.perf_counter() - start, len(request), len(response), response.split(b"\r\n\r\n", 1)[-1]


def coap_option(delta, value):
    def nibble(n):
        if n < 13:
            return n, b""
        if n < 269:
            return 13, bytes([n - 13])
        return 14, (n - 269).to_bytes(2, "big")
    d, d_ext = nibble(delta)
    l, l_ext = nibble(len(value))
    return bytes([(d << 4) | l]) + d_ext + l_ext + value


def coap_payload(message):
    i = 4 + (message[0] & 0x0F)
    while i < len(message) and message[i] != 0xFF:
        delta, length = message[i] >> 4, message[i] & 0x0F
        i += 1
        i += {13: 1, 14: 2}.get(delta, 0)
        if length == 13:
            length = message[i] + 13
            i += 1
        elif length == 14:
            length = int.from_bytes(message[i:i + 2], "big") + 269
            i += 2
        i += length
    return message[i + 1:]


def coap(method, path, payload):
    token = os.urandom(2)
    message_id = random.randint(0, 0xFFFF)
    code = {"GET": 1, "POST": 2}[method]
    request = bytes([0x40 | len(token), code]) + message_id.to_bytes(2, "big") + token
    previous = 0
    for part in path.split("/"):
        request += coap_option(11 - previous, part.encode())
        previous = 11
    if payload:
        request += b"\xff" + payload

    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
        s.settimeout(5)
        start = time.perf_counter()
        s.sendto(request, (ESP32_IP, 5683))
        while True:
            response, _ = s.recvfrom(2048)
            if response[4:4 + (response[0] & 0x0F)] == token:
                break
    return time.perf_counter() - start, len(request), len(response), coap_payload(response)


def mqtt_size(topic, payload):
    remaining = 2 + len(topic) + len(payload)
    return 1 + (1 if remaining < 128 else 2) + remaining


mqtt_state = {"client": None, "event": threading.Event()}


def mqtt_client():
    if mqtt_state["client"] is None:
        import paho.mqtt.client as paho

        def on_message(client, userdata, msg):
            if msg.retain:
                return
            mqtt_state[msg.topic.rsplit("/", 1)[-1]] = (time.perf_counter(), msg.payload)
            if msg.topic.endswith("/leds"):
                mqtt_state["event"].set()

        client = paho.Client(paho.CallbackAPIVersion.VERSION2)
        client.on_message = on_message
        client.connect(MQTT_BROKER, 1883)
        client.subscribe(MQTT_TOPIC + "/#")
        client.loop_start()
        time.sleep(2)
        mqtt_state["client"] = client
    return mqtt_state["client"]


def mqtt(method, command, payload):
    client = mqtt_client()
    mqtt_state["event"].clear()
    start = time.perf_counter()
    client.publish(MQTT_TOPIC + "/cmd", command)
    if not mqtt_state["event"].wait(5):
        raise TimeoutError("no answer from the ESP32 over MQTT")
    arrived, leds = mqtt_state["leds"]
    sent = mqtt_size(MQTT_TOPIC + "/cmd", command.encode())
    received = mqtt_size(MQTT_TOPIC + "/status", b'{"status":"active"}') + mqtt_size(MQTT_TOPIC + "/leds", leds)
    return arrived - start, sent, received, leds


def mqtt_push(seconds=30):
    mqtt_client()
    mqtt_state.pop("accelerometer", None)
    count, size, last = 0, 0, None
    end = time.time() + seconds
    while time.time() < end:
        item = mqtt_state.get("accelerometer")
        if item and item is not last:
            last = item
            count += 1
            size += mqtt_size(MQTT_TOPIC + "/accelerometer", item[1])
        time.sleep(0.01)
    if count:
        print(f"\nmqtt push: {count} messages accelerometer en {seconds} s, {size // count} octets MQTT par message, "
              f"aucune requête envoyée par le client")


PROTOCOLS = {"http": http, "coap": coap, "mqtt": mqtt}


def energy_uj(protocol, bytes_to_esp, bytes_from_esp):
    f = FRAMES[protocol]
    t_tx = (bytes_from_esp + f["tx"] * (f["header"] + MAC_OVERHEAD)) * 8 / PHY_RATE
    t_rx = (bytes_to_esp + f["rx"] * (f["header"] + MAC_OVERHEAD)) * 8 / PHY_RATE
    return VOLTAGE * (I_TX * t_tx + I_RX * t_rx) * 1e6


def run(selected):
    rows = []
    for test, calls in TESTS.items():
        for protocol, (method, path, payload) in calls.items():
            if protocol not in selected:
                continue
            send = PROTOCOLS[protocol]
            _, _, _, body = send(method, path, payload)
            print(f"{protocol} {test}: {body.decode(errors='replace')}")
            latencies = []
            for _ in range(N):
                latency, sent, received, _ = send(method, path, payload)
                latencies.append(latency)
                time.sleep(0.05)
            f = FRAMES[protocol]
            latency = statistics.median(latencies)
            wire = sent + received + (f["tx"] + f["rx"]) * f["header"]
            rows.append((test, protocol, latency * 1000, sent, received, f["tx"] + f["rx"], wire,
                         energy_uj(protocol, sent, received)))

    lines = ["| test | protocole | latence médiane (ms) | octets envoyés | octets reçus | paquets IP | octets sur le réseau | énergie radio ESP estimée (µJ) |",
             "|---|---|---|---|---|---|---|---|"]
    for r in rows:
        lines.append(f"| {r[0]} | {r[1]} | {r[2]:.1f} | {r[3]} | {r[4]} | {r[5]} | {r[6]} | {r[7]:.0f} |")
    table = "\n".join(lines)
    print("\n" + table)
    with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "results.md"), "a", encoding="utf-8") as out:
        out.write(f"\n### {LABEL} ({N} requêtes par cas, {time.strftime('%d/%m %H:%M')})\n\n{table}\n")
    if "mqtt" in selected:
        mqtt_push()


if __name__ == "__main__":
    run(sys.argv[1:] or list(PROTOCOLS))
