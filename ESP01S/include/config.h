#pragma once

/*
 * Local network configuration.
 * Keep real passwords out of shared commits when this project becomes versioned.
 */
#define WIFI_SSID "cc"
#define WIFI_PASSWORD "12345678"

/* 已不再使用本地 NTP / 高德 API, 字段保留仅为兼容旧 config 文件, 不再读 */
#if 0
#define AMAP_WEB_KEY "74b3480655dfc3c70059db391b33e83e"
#define AMAP_CITY_ADCODE "330100"
#define AMAP_CITY_LABEL "HANGZHOU"
#define AMAP_WEATHER_HOST "restapi.amap.com"
#define AMAP_WEATHER_PATH "/v3/weather/weatherInfo"
#endif

#define DEVICE_ID "nfc-attendance-esp01s"
#define UART_BAUD 115200

#define MQTT_HOST "120.26.111.75"
#define MQTT_PORT 2095
#define MQTT_CLIENT_ID "esp01s-nfc-001"
#define MQTT_TOPIC_PREFIX "nfc-attendance"
#define MQTT_CONNECT_TIMEOUT_MS 8000UL
/* 单条 ESP01+TIME / ESP01+WEATHER? 请求的等待时长. 默认 5s,
   Broker 在 1s 内一般就会回 4G/WiFi 出网 NTP 请求 + 高德天气. */
#define MQTT_REQUEST_TIMEOUT_MS 5000UL

#define TZ_OFFSET_HOURS 8

#define WIFI_CONNECT_TIMEOUT_MS 8000UL
#define AUTO_TIME_INTERVAL_MS 3600000UL
