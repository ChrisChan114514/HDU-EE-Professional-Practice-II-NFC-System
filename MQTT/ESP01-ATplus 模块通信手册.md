# ESP01-ATplus 模块通信手册

## 1. 产品定位

本 ESP01S 固件将 ESP-01S 定位为"增强 AT 外设"，不是系统主控。

ESP01S 上电后只主动完成底层网络准备：连接默认 WiFi、连接 MQTT Broker。
**所有业务数据（NTP 校时、天气查询、考勤记录持久化、设备状态管理）一律委托
给云端 MQTT 平台处理** — ESP01S 不再直接访问 NTP 服务器、不再直接请求高德
天气 API。这样 ESP01 链路再也不依赖 UDP 123 出网、和家里的路由器 DNS 配
置无关。

主控（STM32 或 PC）按需触发 ESP01 指令，ESP01 通过 MQTT 把请求发出，等
Broker 端的后端服务（见 `MQTT/src/server.js`）完成 NTP / 天气 / 数据库等
业务后再把应答透回给主控。

当前默认网络：

| 项目                 | 值                          |
| -------------------- | --------------------------- |
| WiFi SSID            | `cc`                        |
| WiFi Password        | `12345678`                  |
| UART baudrate        | `115200`                    |
| UART format          | `8N1`                       |
| Line ending          | `\r\n` or `\n`              |
| Time zone            | `UTC+8`                     |
| MQTT broker          | `120.26.111.75:2095`        |
| MQTT client id       | `esp01s-nfc-001`            |
| MQTT topic prefix    | `nfc-attendance`            |
| Web console          | `http://120.26.111.75:2096` |

## 2. 通信帧格式

主控发送：

```text
ESP01[+CMD][+ARG...]\r\n
```

ESP01S 应答：

```text
ESP01R+STATUS[+DATA...]\r\n
```

约定：

- 主控命令固定以 `ESP01` 开头。
- 模块应答固定以 `ESP01R` 开头。
- 字段使用 `+` 分隔。
- 字符串数据使用英文双引号包裹。
- 每条命令只产生一条最终应答。
- ESP01S 不主动发送业务信息。

## 3. 指令列表

### 3.1 握手指令

主控发送：

```text
ESP01
```

成功应答：

```text
ESP01R+OK
```

### 3.2 查询 WiFi 连接状态

主控发送：

```text
ESP01+NETCONNECT?
```

应答：

```text
ESP01R+NETCONNECT+OK
ESP01R+NETCONNECT+NO
```

仅表示 ESP01S 是否连接到指定 SSID，与 MQTT Broker / 互联网可达性无关。

### 3.3 获取网络时间（委托 Broker）

> **架构变化**: 不再在 ESP01 上跑 NTP。STM32 / PC 收到此命令时, ESP01 会
> 把请求发给 MQTT Broker, Broker 端 `MQTT/src/server.js` 直接使用服务器
> 系统时间（已 NTP 校准）回复。

主控发送：

```text
ESP01+TIME
```

ESP01 内部动作：

1. 连上 MQTT Broker 后立即订阅 `nfc-attendance/esp01s-nfc-001/response/+`。
2. 收到 `ESP01+TIME` 时, 向 `nfc-attendance/esp01s-nfc-001/request/time`
   发布一条 JSON 请求：
   ```json
   {
     "requestId": "0a1b2c3d",
     "deviceId": "esp01s-nfc-001",
     "uptimeMs": 1234567
   }
   ```
3. 等 Broker 把响应发回 `nfc-attendance/esp01s-nfc-001/response/time`,
   超时 5s。

成功应答：

```text
ESP01R+TIME+"YYYY-MM-DD HH:MM:SS"+WEEKDAY=N+EPOCH=seconds+TZ=+0800
```

示例：

```text
ESP01R+TIME+"2026-07-03 11:40:25"+WEEKDAY=5+EPOCH=1783100025+TZ=+0800
```

字段说明：

| 字段                      | 说明                       |
| ------------------------- | -------------------------- |
| `"YYYY-MM-DD HH:MM:SS"` | 北京时间，24 小时制        |
| `WEEKDAY=N`             | 星期，`1=Mon ... 7=Sun`  |
| `EPOCH=seconds`         | Unix 时间戳                |
| `TZ=+0800`              | 当前时区                   |

失败应答：

```text
ESP01R+TIME+ERR+WIFI          ← ESP01 没连上指定 WiFi
ESP01R+TIME+ERR+MQTTCONNECT  ← ESP01 没连上 Broker
ESP01R+TIME+ERR+PUBLISH       ← publish 不出去
ESP01R+TIME+ERR+TIMEOUT       ← 5s 没收到 Broker 响应
ESP01R+TIME+ERR+BROKER        ← Broker 响应了但 ok=false
ESP01R+TIME+ERR+JSON          ← Broker 响应不是合法 JSON
```

### 3.4 获取当日天气（委托 Broker）

> **架构变化**: 不再在 ESP01 上跑高德 API。Broker 端统一调用高德, 失败
> 由 Broker 兜底 (10 分钟内复用上一次缓存结果)。

主控发送：

```text
ESP01+WEATHER?
```

ESP01 内部动作：与 `ESP01+TIME` 同模式, 但请求主题为
`nfc-attendance/esp01s-nfc-001/request/weather`, 响应主题为
`nfc-attendance/esp01s-nfc-001/response/weather`。

成功应答：

```text
ESP01R+WEATHER+OK+CITY=HANGZHOU+DATE=YYYY-MM-DD+WEEK=N+DAY=CODE+NIGHT=CODE+LOW=night_temp+HIGH=day_temp+UPDATE="YYYY-MM-DD HH:MM:SS"
```

示例：

```text
ESP01R+WEATHER+OK+CITY=HANGZHOU+DATE=2026-07-03+WEEK=5+DAY=MODERATE_RAIN+NIGHT=LIGHT_RAIN+LOW=25+HIGH=29+UPDATE="2026-07-03 11:35:37"
```

字段说明：

| 字段                | 说明                  |
| ------------------- | --------------------- |
| `CITY=HANGZHOU`   | 默认天气城市          |
| `DATE=YYYY-MM-DD` | 预报日期              |
| `WEEK=N`          | 高德返回的星期字段    |
| `DAY=CODE`        | 白天天气代码          |
| `NIGHT=CODE`      | 夜间天气代码          |
| `LOW=night_temp`  | 夜间低温，摄氏度      |
| `HIGH=day_temp`   | 白天高温，摄氏度      |
| `UPDATE="..."`    | 高德天气发布时间      |

天气代码值：

| Code              | 含义       |
| ----------------- | ---------- |
| `SUNNY`         | 晴         |
| `CLOUDY`        | 多云       |
| `OVERCAST`      | 阴         |
| `LIGHT_RAIN`    | 小雨/阵雨  |
| `MODERATE_RAIN` | 中雨       |
| `HEAVY_RAIN`    | 大雨/暴雨  |
| `RAIN`          | 其他雨     |
| `THUNDER`       | 雷雨       |
| `SNOW`          | 雪         |
| `FOG`           | 雾         |
| `HAZE`          | 霾         |
| `UNKNOWN`       | 未识别天气 |

失败应答：

```text
ESP01R+WEATHER+ERR+WIFI
ESP01R+WEATHER+ERR+MQTTCONNECT
ESP01R+WEATHER+ERR+PUBLISH
ESP01R+WEATHER+ERR+TIMEOUT
ESP01R+WEATHER+ERR+BROKER        ← 高德 NO_KEY/HTTP+CODE=.../NO_DATA+INFO=...
ESP01R+WEATHER+ERR+JSON
```

### 3.5 查询 MQTT 连接状态

主控发送：

```text
ESP01+MQTTCONNECT?
```

应答：

```text
ESP01R+MQTTCONNECT+OK
ESP01R+MQTTCONNECT+NO
```

### 3.6 发布 MQTT 测试消息

主控发送：

```text
ESP01+MQTTPING
```

成功应答：

```text
ESP01R+MQTTPING+OK
ESP01R+MQTTPING+ERR
```

发布 Topic：

```text
nfc-attendance/esp01s-nfc-001/test
```

Payload：

```json
{"deviceId":"esp01s-nfc-001","type":"test","message":"hello","uptimeMs":12345,"rssi":-45}
```

### 3.7 发布 MQTT 心跳

主控发送：

```text
ESP01+MQTTHEARTBEAT
```

成功应答：

```text
ESP01R+MQTTHEARTBEAT+OK
ESP01R+MQTTHEARTBEAT+ERR
```

发布 Topic：

```text
nfc-attendance/esp01s-nfc-001/heartbeat
```

### 3.8 发布 MQTT 模拟刷卡记录

主控发送：

```text
ESP01+MQTTCARD+CARDID=000001+UID=A1B2C3D4+NAME=DEMO+MODE=IN+TIME=2026-07-03_12:00:00
```

字段说明：

| 字段       | 说明                                                        |
| ---------- | ----------------------------------------------------------- |
| `CARDID` | 工号或卡号                                                  |
| `UID`    | NFC 卡 UID                                                  |
| `NAME`   | ASCII 测试姓名；STM32 正式接入时可只传员工编号              |
| `MODE`   | `IN` / `OUT` / `INOUT`                                |
| `TIME`   | 事件时间。建议使用 `YYYY-MM-DD_HH:MM:SS`                |

成功应答：

```text
ESP01R+MQTTCARD+OK
ESP01R+MQTTCARD+ERR
```

发布 Topic：

```text
nfc-attendance/esp01s-nfc-001/attendance
```

Payload：

```json
{
  "deviceId":"esp01s-nfc-001",
  "type":"attendance",
  "cardId":"000001",
  "uid":"A1B2C3D4",
  "name":"DEMO",
  "mode":"IN",
  "eventTime":"2026-07-03_12:00:00",
  "uptimeMs":12345
}
```

### 3.9 软件复位（保留）

主控发送：

```text
ESP01+RST
```

应答：

```text
ESP01R+RST+OK
```

100ms 后 ESP01S 复位重启。

## 4. MQTT 请求 / 响应主题一览

所有主题统一前缀 `nfc-attendance/<deviceId>/`。`<deviceId>` 当前为
`esp01s-nfc-001`, 由固件 `config.h` 中 `MQTT_CLIENT_ID` 决定。

| 方向     | 主题                                                     | 用途                                          |
| -------- | -------------------------------------------------------- | --------------------------------------------- |
| ESP01→Broker (订阅) | `nfc-attendance/esp01s-nfc-001/request/time`       | 请求当前服务器时间                            |
| ESP01←Broker | `nfc-attendance/esp01s-nfc-001/response/time`      | 返回时间 JSON                                 |
| ESP01→Broker (订阅) | `nfc-attendance/esp01s-nfc-001/request/weather`    | 请求默认城市天气                              |
| ESP01←Broker | `nfc-attendance/esp01s-nfc-001/response/weather`   | 返回天气 JSON                                 |
| ESP01→Broker | `nfc-attendance/esp01s-nfc-001/test`               | 连通性 ping (`ESP01+MQTTPING`)               |
| ESP01→Broker | `nfc-attendance/esp01s-nfc-001/heartbeat`          | 设备心跳 (`ESP01+MQTTHEARTBEAT`)            |
| ESP01→Broker | `nfc-attendance/esp01s-nfc-001/attendance`         | 模拟/真实考勤记录 (`ESP01+MQTTCARD+...`)     |

### Request payload（统一格式）

```json
{
  "requestId": "0a1b2c3d",
  "deviceId":  "esp01s-nfc-001",
  "uptimeMs":  1234567
}
```

### Response payload (`response/time`)

成功：

```json
{
  "requestId": "0a1b2c3d",
  "deviceId":  "esp01s-nfc-001",
  "ok": true,
  "iso":     "2026-07-03 11:40:25",
  "epoch":   1783100025,
  "tz":      "+0800",
  "weekday": 5
}
```

失败：

```json
{
  "requestId": "0a1b2c3d",
  "deviceId":  "esp01s-nfc-001",
  "ok": false,
  "err": "ERR_CODE"
}
```

### Response payload (`response/weather`)

成功：

```json
{
  "requestId": "0a1b2c3d",
  "deviceId":  "esp01s-nfc-001",
  "ok": true,
  "city":      "HANGZHOU",
  "date":      "2026-07-03",
  "week":      "5",
  "dayCode":   "MODERATE_RAIN",
  "nightCode": "LIGHT_RAIN",
  "low":       "25",
  "high":      "29",
  "updatedAt": "2026-07-03 11:35:37"
}
```

失败：

```json
{
  "requestId": "0a1b2c3d",
  "deviceId":  "esp01s-nfc-001",
  "ok": false,
  "err": "NO_KEY" | "HTTP+CODE=502" | "NO_DATA+INFO=..." | "JSON" | ...
}
```

### 请求关联规则

- 每个 request 必须带 `requestId` (8 位 hex 字符串即可), Broker 端原样回传。
- Broker 可缓存 10 分钟内的天气 (`WEATHER_CACHE_MS=600000`),
  多次 `ESP01+WEATHER?` 命中缓存会附加 `cached:true`。
- ESP01 收到 `response/<cmd>` 时按 `requestId` 字段匹配当前 in-flight 请求,
  仅命中才会更新 `pending.done=true`, 避免串扰。

## 5. 通用错误

未知命令：

```text
ESP01R+ERR+UNKNOWN+<raw-command>
```

命令过长：

```text
ESP01R+ERR+LINE_TOO_LONG
```

## 6. STM32 接入建议

STM32 侧建议把 USART 接收行缓冲按前缀分流：

- `ESP01R+...` 交给 ESP01S 外设解析器。
- 其他已有调试或写卡协议继续走原来的处理逻辑。

第一阶段只需要支持：

1. 上电后延迟几秒，发送 `ESP01`，等待 `ESP01R+OK`。
2. 发送 `ESP01+NETCONNECT?`，收到 `ESP01R+NETCONNECT+OK` 后认为 ESP01S 已接入指定 WiFi。
3. 需要校时时发送 `ESP01+TIME`。
4. 收到 `ESP01R+TIME+"..."` 后解析年月日时分秒和 `WEEKDAY`，调用 `RTC_SetTime()`。
5. 需要刷新待机天气时发送 `ESP01+WEATHER?`，缓存 `DAY/NIGHT/LOW/HIGH/UPDATE` 后由 OLED 轮播显示。
6. 需要联网后台时发送 `ESP01+MQTTCONNECT?`。
7. STM32 按自己的任务节拍发送 `ESP01+MQTTHEARTBEAT` 和 `ESP01+MQTTCARD+...`。

注意现在 `ESP01+TIME` / `ESP01+WEATHER?` 的应答已改为经过 Broker 转发,
单次响应最长 5s 超时 (`MQTT_REQUEST_TIMEOUT_MS`), STM32 串口超时建议设
到 8s 以容纳网络抖动。
