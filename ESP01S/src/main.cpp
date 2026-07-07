#include <Arduino.h>
#include <ArduinoJson.h>
#include <ESP8266WiFi.h>
#include <PubSubClient.h>
#include <WiFiClient.h>

#include "config.h"

static char rxLine[160];
static size_t rxLen = 0;
static WiFiClient mqttWifiClient;
static PubSubClient mqttClient(mqttWifiClient);

/* 缓存最近一次成功从 Broker 拿到的"服务器时间", 供 ESP01+MQTTCARD 无外部 TIME
   时作为兜底, 也方便 echo 给调试工具. */
static struct {
    bool valid;
    long epoch;
    char tz[8];
} cachedTime = {false, 0, "+0800"};

/* 一次"在飞"请求的中间状态: 发请求 → 等响应 → 解析输出. */
static struct {
    bool active;
    char requestId[20];
    char cmd[16];          // "time" / "weather"
    unsigned long deadline;
    bool done;
    bool ok;
    char body[320];
} pending = {false, "", "", 0, false, false, ""};

/* MQTT client 已订阅过本设备的 response/+ 主题. */
static bool responsesSubscribed = false;

/* === Forward declarations (避免 static 函数顺序问题) === */
static bool connectMqtt();
static void onMqttMessage(char *topic, byte *payload, unsigned int length);

/* ============================================================ */
/* WiFi                                                      */
/* ============================================================ */

static bool hasRealWifiConfig()
{
  return strlen(WIFI_SSID) > 0 && strcmp(WIFI_SSID, "YOUR_WIFI_SSID") != 0;
}

static bool connectWifi()
{
  if (!hasRealWifiConfig()) {
    return false;
  }

  if (WiFi.status() == WL_CONNECTED) {
    return true;
  }

  WiFi.mode(WIFI_STA);
  WiFi.persistent(false);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  const uint32_t start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < WIFI_CONNECT_TIMEOUT_MS) {
    delay(250);
    yield();
  }

  return WiFi.status() == WL_CONNECTED;
}

static bool isConnectedToConfiguredWifi()
{
  return WiFi.status() == WL_CONNECTED && WiFi.SSID() == WIFI_SSID;
}

static void emitNetConnectStatus()
{
  if (!isConnectedToConfiguredWifi()) {
    connectWifi();
  }
  Serial.println(isConnectedToConfiguredWifi() ? F("ESP01R+NETCONNECT+OK") : F("ESP01R+NETCONNECT+NO"));
}

/* ============================================================ */
/* MQTT                                                      */
/* ============================================================ */

static void makeTopic(char *topic, size_t topicSize, const char *suffix)
{
  snprintf(topic, topicSize, "%s/%s/%s", MQTT_TOPIC_PREFIX, MQTT_CLIENT_ID, suffix);
}

static bool mqttPublishRaw(const char *topic, const char *payload)
{
  return mqttClient.publish(topic, payload);
}

static bool mqttPublishJson(const char *suffix, const char *payload)
{
  if (!connectMqtt()) {
    return false;
  }
  char topic[96];
  makeTopic(topic, sizeof(topic), suffix);
  return mqttPublishRaw(topic, payload);
}

static void subscribeResponseTopics()
{
  if (responsesSubscribed) {
    return;
  }
  char topic[96];
  snprintf(topic, sizeof(topic), "%s/%s/response/+", MQTT_TOPIC_PREFIX, MQTT_CLIENT_ID);
  mqttClient.subscribe(topic);
  responsesSubscribed = true;
}

static bool connectMqtt()
{
  if (!connectWifi()) {
    return false;
  }

  if (!mqttClient.connected()) {
    mqttClient.setServer(MQTT_HOST, MQTT_PORT);
    mqttClient.setCallback(onMqttMessage);  // 注册响应回调, 否则 onMqttMessage 永远不触发
    const uint32_t start = millis();
    while (!mqttClient.connected() && millis() - start < MQTT_CONNECT_TIMEOUT_MS) {
      if (mqttClient.connect(MQTT_CLIENT_ID)) {
        break;
      }
      delay(500);
      yield();
    }
  }

  if (mqttClient.connected()) {
    subscribeResponseTopics();
  }
  return mqttClient.connected();
}

static void emitMqttConnectStatus()
{
  Serial.println(connectMqtt() ? F("ESP01R+MQTTCONNECT+OK") : F("ESP01R+MQTTCONNECT+NO"));
}

static void emitMqttPing()
{
  char payload[192];
  snprintf(payload, sizeof(payload),
           "{\"deviceId\":\"%s\",\"type\":\"test\",\"message\":\"hello\",\"uptimeMs\":%lu,\"rssi\":%d}",
           MQTT_CLIENT_ID,
           millis(),
           WiFi.status() == WL_CONNECTED ? WiFi.RSSI() : 0);

  Serial.println(mqttPublishJson("test", payload) ? F("ESP01R+MQTTPING+OK") : F("ESP01R+MQTTPING+ERR"));
}

static void emitMqttHeartbeat()
{
  char payload[192];
  snprintf(payload, sizeof(payload),
           "{\"deviceId\":\"%s\",\"type\":\"heartbeat\",\"uptimeMs\":%lu,\"rssi\":%d}",
           MQTT_CLIENT_ID,
           millis(),
           WiFi.status() == WL_CONNECTED ? WiFi.RSSI() : 0);

  Serial.println(mqttPublishJson("heartbeat", payload) ? F("ESP01R+MQTTHEARTBEAT+OK") : F("ESP01R+MQTTHEARTBEAT+ERR"));
}

/* ============================================================ */
/* MQTT 请求/响应: TIME / WEATHER 都走后端 broker                */
/* ============================================================ */

static void makeRequestId(char *out, size_t outSize)
{
  snprintf(out, outSize, "%08lx", (unsigned long)ESP.getCycleCount() ^ millis());
}

/* 解析响应 payload 到 pending. 在 mqttClient loop 中被回调. */
static void onMqttMessage(char *topic, byte *payload, unsigned int length)
{
  if (!pending.active) {
    return;
  }
  // 只接收本设备 response/<cmd>
  char expectedPrefix[96];
  snprintf(expectedPrefix, sizeof(expectedPrefix),
           "%s/%s/response/", MQTT_TOPIC_PREFIX, MQTT_CLIENT_ID);
  if (strncmp(topic, expectedPrefix, strlen(expectedPrefix)) != 0) {
    return;
  }

  int n = (int)length;
  if (n >= (int)sizeof(pending.body)) {
    n = (int)sizeof(pending.body) - 1;
  }
  memcpy(pending.body, payload, n);
  pending.body[n] = '\0';

  StaticJsonDocument<320> doc;
  if (deserializeJson(doc, pending.body)) {
    return;
  }
  const char *reqId = doc["requestId"] | "";
  if (strcmp(reqId, pending.requestId) != 0) {
    return;
  }
  pending.done = true;
  pending.ok = doc["ok"] | false;
}

static bool publishAndWait(const char *cmd)
{
  if (!connectMqtt()) {
    Serial.print(F("ESP01R+"));
    Serial.print(cmd);
    Serial.println(F("+ERR+MQTTCONNECT"));
    return false;
  }

  // 重置 pending
  pending.active = true;
  pending.done = false;
  pending.ok = false;
  pending.body[0] = '\0';
  makeRequestId(pending.requestId, sizeof(pending.requestId));
  strncpy(pending.cmd, cmd, sizeof(pending.cmd) - 1);
  pending.cmd[sizeof(pending.cmd) - 1] = '\0';
  pending.deadline = millis() + MQTT_REQUEST_TIMEOUT_MS;

  char topic[96];
  snprintf(topic, sizeof(topic), "%s/%s/request/%s",
           MQTT_TOPIC_PREFIX, MQTT_CLIENT_ID, cmd);

  char payload[160];
  StaticJsonDocument<128> doc;
  doc["requestId"] = pending.requestId;
  doc["deviceId"] = MQTT_CLIENT_ID;
  doc["uptimeMs"] = millis();
  serializeJson(doc, payload, sizeof(payload));

  if (!mqttPublishRaw(topic, payload)) {
    pending.active = false;
    Serial.print(F("ESP01R+"));
    Serial.print(cmd);
    Serial.println(F("+ERR+PUBLISH"));
    return false;
  }

  while (millis() < pending.deadline && !pending.done) {
    mqttClient.loop();
    delay(20);
    yield();
  }

  bool ok = pending.done && pending.ok;
  bool timedOut = !pending.done;
  pending.active = false;
  return ok && !timedOut;
}

static void emitTime()
{
  if (!connectWifi()) {
    Serial.println(F("ESP01R+TIME+ERR+WIFI"));
    return;
  }
  if (!publishAndWait("time")) {
    if (!pending.done) {
      Serial.println(F("ESP01R+TIME+ERR+TIMEOUT"));
    } else {
      /* broker 回了但 ok=false; 把 err 字段带出来, 方便排查 */
      StaticJsonDocument<256> doc;
      if (!deserializeJson(doc, pending.body)) {
        const char *err = doc["err"] | "UNKNOWN";
        Serial.printf("ESP01R+TIME+ERR+BROKER+%s\r\n", err);
      } else {
        Serial.println(F("ESP01R+TIME+ERR+BROKER"));
      }
    }
    pending.body[0] = '\0';
    return;
  }

  StaticJsonDocument<320> doc;
  if (deserializeJson(doc, pending.body)) {
    Serial.println(F("ESP01R+TIME+ERR+JSON"));
    return;
  }

  long epoch = doc["epoch"] | 0;
  const char *iso = doc["iso"] | "";
  const char *tz = doc["tz"] | "+0800";
  int weekday = doc["weekday"] | 1;
  cachedTime.valid = true;
  cachedTime.epoch = epoch;
  strncpy(cachedTime.tz, tz, sizeof(cachedTime.tz) - 1);
  cachedTime.tz[sizeof(cachedTime.tz) - 1] = '\0';

  Serial.printf("ESP01R+TIME+\"%s\"+WEEKDAY=%d+EPOCH=%ld+TZ=%s\r\n",
                iso, weekday, epoch, tz);
}

static void emitWeather()
{
  if (!connectWifi()) {
    Serial.println(F("ESP01R+WEATHER+ERR+WIFI"));
    return;
  }
  if (!publishAndWait("weather")) {
    if (!pending.done) {
      Serial.println(F("ESP01R+WEATHER+ERR+TIMEOUT"));
    } else {
      /* broker 回了但 ok=false; 把 err 字段带出来, 方便排查 */
      StaticJsonDocument<256> doc;
      if (!deserializeJson(doc, pending.body)) {
        const char *err = doc["err"] | "UNKNOWN";
        Serial.printf("ESP01R+WEATHER+ERR+BROKER+%s\r\n", err);
      } else {
        Serial.println(F("ESP01R+WEATHER+ERR+BROKER"));
      }
    }
    pending.body[0] = '\0';
    return;
  }

  StaticJsonDocument<320> doc;
  if (deserializeJson(doc, pending.body)) {
    Serial.println(F("ESP01R+WEATHER+ERR+JSON"));
    return;
  }

  const char *city = doc["city"] | "HANGZHOU";
  const char *date = doc["date"] | "0000-00-00";
  const char *week = doc["week"] | "0";
  const char *dayCode = doc["dayCode"] | "UNKNOWN";
  const char *nightCode = doc["nightCode"] | "UNKNOWN";
  const char *low = doc["low"] | "--";
  const char *high = doc["high"] | "--";
  const char *updated = doc["updatedAt"] | "";

  Serial.printf("ESP01R+WEATHER+OK+CITY=%s+DATE=%s+WEEK=%s+DAY=%s+NIGHT=%s+LOW=%s+HIGH=%s+UPDATE=\"%s\"\r\n",
                city, date, week, dayCode, nightCode, low, high, updated);
}

/* ============================================================ */
/* ESP01+MQTTCARD                                            */
/* ============================================================ */

static const char *findField(const char *line, const char *key, char *out, size_t outSize, const char *fallback)
{
  const char *p = strstr(line, key);
  if (p == nullptr) {
    strlcpy(out, fallback, outSize);
    return out;
  }

  p += strlen(key);
  size_t n = 0;
  while (*p != '\0' && *p != '+' && n + 1 < outSize) {
    out[n++] = *p++;
  }
  out[n] = '\0';
  return out;
}

static void emitMqttCard(const char *line)
{
  char cardId[24];
  char uid[24];
  char name[24];
  char mode[12];
  char eventTime[40];

  findField(line, "CARDID=", cardId, sizeof(cardId), "000001");
  findField(line, "UID=", uid, sizeof(uid), "A1B2C3D4");
  findField(line, "NAME=", name, sizeof(name), "DEMO");
  findField(line, "MODE=", mode, sizeof(mode), "IN");
  findField(line, "TIME=", eventTime, sizeof(eventTime), "");

  if (eventTime[0] == '\0' && cachedTime.valid) {
    long e = cachedTime.epoch;
    long h = (e / 3600 + 8) % 24;            // 视作北京时间显示
    long m = (e / 60) % 60;
    long s = e % 60;
    // 这里只用来回显一个粗略的 hh:mm:ss, STM32 已经在它自己的 RTC 里拿到时间了
    snprintf(eventTime, sizeof(eventTime), "20%02ld-%02ld-%02ld_%02ld:%02ld:%02ld",
             (long)((e / 31536000) % 100), (long)((e / 2592000) % 12) + 1, (long)((e / 86400) % 30) + 1,
             h, m, s);
  }

  char payload[320];
  snprintf(payload, sizeof(payload),
           "{\"deviceId\":\"%s\",\"type\":\"attendance\",\"cardId\":\"%s\",\"uid\":\"%s\",\"name\":\"%s\",\"mode\":\"%s\",\"eventTime\":\"%s\",\"uptimeMs\":%lu}",
           MQTT_CLIENT_ID,
           cardId,
           uid,
           name,
           mode,
           eventTime,
           millis());

  Serial.println(mqttPublishJson("attendance", payload) ? F("ESP01R+MQTTCARD+OK") : F("ESP01R+MQTTCARD+ERR"));
}

/* ============================================================ */
/* 串口命令分发                                                */
/* ============================================================ */

static void handleCommand(char *line)
{
  while (*line == ' ' || *line == '\t') {
    ++line;
  }

  if (strcasecmp(line, "ESP01") == 0) {
    Serial.println(F("ESP01R+OK"));
  } else if (strcasecmp(line, "ESP01+NETCONNECT?") == 0) {
    emitNetConnectStatus();
  } else if (strcasecmp(line, "ESP01+TIME") == 0) {
    emitTime();
  } else if (strcasecmp(line, "ESP01+WEATHER?") == 0) {
    emitWeather();
  } else if (strcasecmp(line, "ESP01+MQTTCONNECT?") == 0) {
    emitMqttConnectStatus();
  } else if (strcasecmp(line, "ESP01+MQTTPING") == 0) {
    emitMqttPing();
  } else if (strcasecmp(line, "ESP01+MQTTHEARTBEAT") == 0) {
    emitMqttHeartbeat();
  } else if (strncasecmp(line, "ESP01+MQTTCARD", strlen("ESP01+MQTTCARD")) == 0) {
    emitMqttCard(line);
  } else if (strcasecmp(line, "ESP01+RST") == 0) {
    Serial.println(F("ESP01R+RST+OK"));
    delay(100);
    ESP.restart();
  } else if (line[0] != '\0') {
    Serial.print(F("ESP01R+ERR+UNKNOWN+"));
    Serial.println(line);
  }
}

static void pollSerial()
{
  while (Serial.available() > 0) {
    const char c = static_cast<char>(Serial.read());
    if (c == '\n' || c == '\r') {
      if (rxLen > 0) {
        rxLine[rxLen] = '\0';
        handleCommand(rxLine);
        rxLen = 0;
      }
    } else if (rxLen < sizeof(rxLine) - 1) {
      rxLine[rxLen++] = c;
    } else {
      rxLen = 0;
      Serial.println(F("ESP01R+ERR+LINE_TOO_LONG"));
    }
  }
}

/* ============================================================ */
/* setup / loop                                             */
/* ============================================================ */

void setup()
{
  Serial.begin(UART_BAUD);
  Serial.setTimeout(50);
  delay(200);

  WiFi.mode(WIFI_STA);
  if (connectWifi()) {
    /* 后端 broker 负责时间与天气, ESP01 不再自己跑 NTP / 高德 HTTP.
       只在 WiFi/MQTT 通了之后订阅本设备的 response/+ 主题. */
    connectMqtt();
  }
  /* 上电不再打印 BOOT/READY. 改用 ESP01R+OK 一次性握手即可. */
}

void loop()
{
  pollSerial();
  mqttClient.loop();

  if (WiFi.status() != WL_CONNECTED && hasRealWifiConfig()) {
    static uint32_t lastReconnectMs = 0;
    if (millis() - lastReconnectMs > 15000UL) {
      lastReconnectMs = millis();
      connectWifi();
    }
  }

  if (WiFi.status() == WL_CONNECTED && !mqttClient.connected()) {
    static uint32_t lastMqttReconnectMs = 0;
    if (millis() - lastMqttReconnectMs > 5000UL) {
      lastMqttReconnectMs = millis();
      connectMqtt();
    }
  }

  delay(10);
}
