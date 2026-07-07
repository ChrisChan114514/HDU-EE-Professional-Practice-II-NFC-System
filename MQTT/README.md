# NFC Attendance MQTT Demo

This directory contains the first MQTT demo platform:

- MQTT broker on TCP `2095`
- Backend HTTP API on `2096`
- Web console on `2096`
- In-memory device, heartbeat, test-message, and attendance-record tracking

The target deployment address is:

```text
MQTT broker: 120.26.111.75:2095
Web console: http://120.26.111.75:2096
```

## Run locally

```powershell
cd D:\STM32Project\202607NFC\MQTT
npm install
npm start
```

Then open:

```text
http://127.0.0.1:2096
```

## ESP01S linked demo

ESP01S is configured to connect to:

```text
120.26.111.75:2095
```

After deploying this MQTT service to that server and flashing ESP01S, run the serial demo:

```powershell
cd D:\STM32Project\202607NFC\ESP01S\pyserialTest
python -m pip install -r .\requirements.txt
python .\esp01_at_test.py -p COM17 -b 115200
```

The script sends these ESP01 commands:

```text
ESP01
ESP01+NETCONNECT?
ESP01+TIME
ESP01+WEATHER?
ESP01+MQTTCONNECT?
ESP01+MQTTPING
ESP01+MQTTHEARTBEAT
ESP01+MQTTCARD+CARDID=000001+UID=A1B2C3D4+NAME=DEMO+MODE=IN+TIME=2026-07-02_12:00:00
```

Open the web console on `http://120.26.111.75:2096` to see test messages, heartbeat state, and the simulated card record.

## Topics

ESP01S publishes JSON payloads to:

| Topic | Purpose |
| --- | --- |
| `nfc-attendance/<deviceId>/test` | Connectivity test message |
| `nfc-attendance/<deviceId>/heartbeat` | Device heartbeat |
| `nfc-attendance/<deviceId>/attendance` | Simulated or real card attendance record |

## Payload examples

Test:

```json
{"deviceId":"esp01s-nfc-001","type":"test","message":"hello","uptimeMs":12345}
```

Heartbeat:

```json
{"deviceId":"esp01s-nfc-001","type":"heartbeat","uptimeMs":12345,"rssi":-45}
```

Attendance:

```json
{"deviceId":"esp01s-nfc-001","type":"attendance","cardId":"000001","uid":"A1B2C3D4","name":"DEMO","mode":"IN","eventTime":"2026-07-02 12:00:00"}
```

## HTTP API

| Method | Path | Description |
| --- | --- | --- |
| `GET` | `/api/status` | Broker/backend status |
| `GET` | `/api/devices` | Known device state |
| `GET` | `/api/events` | Recent MQTT events |
| `GET` | `/api/attendance` | Recent attendance records |
