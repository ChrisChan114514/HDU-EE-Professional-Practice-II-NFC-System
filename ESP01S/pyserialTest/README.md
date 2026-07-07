# ESP01 + MQTT 联通性测试

本脚本合并完成两件事:

1. **MQTT / Web 侧**: 验证 120.26.111.75:2095 Broker 与 :2096 Web Console
2. **串口侧**: 验证 ESP01S 固件应对各类 `ESP01+...` 指令 + ESP01→Broker→PC loopback

设计上是为了让你拿到 ESP01 + MQTT 服务起来之后,只需在 conda esp8266 环境里跑一条命令,
不用关心串口是 COMx:

```powershell
python .\esp01_at_test.py
```

默认走 `--mode auto` 流程:

1. 直连 Broker (mqtts 协议级握手)
2. 拉一次 Web Console API 确认 HTTP 200
3. 自动扫描 CH340 USB-Serial (VID=1A86 PID=7523) 找到 ESP01
4. 跑全部 ESP01 AT 串口用例
5. ESP01 → Broker → PC loopback 验证三条消息 (test / heartbeat / attendance)

## 安装依赖

推荐先激活 conda esp8266 环境再装:

```powershell
conda activate esp8266
python -m pip install -r .\requirements.txt
```

依赖:

- `pyserial` - 串口通信与自动枚举
- `paho-mqtt` - MQTT 客户端(直连 Broker + 订阅 ESP01 发布)
- `requests` - 拉取 Web Console HTTP API

## 运行模式

| `--mode`     | 用途                                                       | 是否依赖 ESP01 |
|--------------|------------------------------------------------------------|----------------|
| `auto` (默认)| broker + http + 自动扫串口 → serial + loopback            | 部分依赖 ESP01 |
| `serial`     | 仅 ESP01 本地串口应答测试                                  | 是             |
| `broker`     | 仅本机直连 120.26.111.75:2095 验证 Broker + 拉 API 看设备  | 否             |
| `backend`    | 用 PC 模拟 ESP01 发 request/time + request/weather, 等 broker 回响应 | 否(纯 PC) |
| `loopback`   | 订阅 ESP01 即将发布的主题, 触发 ESP01 发布, 验证端到端     | 是             |
| `http`       | 仅探 `http://120.26.111.75:2096` 的 4 个 API               | 否             |
| `all`        | 串口 + broker + loopback + http                            | 部分依赖 ESP01 |

## 常用调用

```powershell
cd D:\STM32Project\202607NFC\ESP01S\pyserialTest

REM === 默认: 一条命令全跑 ===
python .\esp01_at_test.py

REM === 仅做 ESP01 串口自检 + loopback ===
python .\esp01_at_test.py --mode serial

REM === 烧录完首轮握手诊断(不发断言, 把 ESP01 真吐什么全打出来)===
python .\esp01_at_test.py --mode probe --boot-wait 3

REM === 强制跳过 broker/http 自检, 直接走串口 ===
python .\esp01_at_test.py --skip-broker

REM === 仅验证 Broker 联通(无需 ESP01) ===
python .\esp01_at_test.py --mode broker

REM === PC 模拟 ESP01 发 request/time + request/weather 看 broker 是否回 ===
REM === (这条单独验证 server.js 的 request handler, 不需要 ESP01 在线) ===
python .\esp01_at_test.py --mode backend

REM === 仅验证 Web Console ===
python .\esp01_at_test.py --mode http

REM === 手动指定 COMx, 不使用自动扫描 ===
python .\esp01_at_test.py -p COM18

REM === 查看当前枚举到的串口 ===
python .\esp01_at_test.py --list-ports
```

参数:

| 参数                | 默认值                  | 含义                                              |
|---------------------|-------------------------|---------------------------------------------------|
| `--mode`            | `auto`                  | 运行模式                                          |
| `-p`, `--port`      | 自动扫描                | ESP01 串口; 不传则按 VID/PID 自动找 CH340        |
| `-b`, `--baud`      | `115200`                | 串口波特率                                        |
| `-t`, `--timeout`   | `30.0`                  | 单条指令响应超时(秒), 也用于 MQTT/HTTP 超时      |
| `--boot-wait`       | `2.0`                   | 打开串口后等待 N 秒, 先让 ESP01 上电乱码吐完       |
| `--broker-host`     | `120.26.111.75`         | MQTT Broker 主机                                  |
| `--broker-port`     | `2095`                  | MQTT Broker 端口                                  |
| `--broker-web-host` | `120.26.111.75`         | Web Console 主机                                  |
| `--broker-web-port` | `2096`                  | Web Console HTTP 端口                             |
| `--device-id`       | `esp01s-nfc-001`        | 与 ESP01S 固件 config.h 的 MQTT_CLIENT_ID 对齐    |
| `--loopback-window` | `8.0`                   | loopback 等待订阅回环的窗口时间(秒)              |
| `--no-payload-check`| -                       | 只校验是否收到消息, 不解析 payload 内容          |
| `--list-ports`      | -                       | 只打印当前枚举到的串口并退出                      |
| `--skip-broker`     | -                       | auto 模式下跳过 broker/http 自检                  |

## CH340 自动扫描策略

执行 `detect_serial_port()` 时按以下顺序匹配:

1. `usb vid=0x1A86 pid=0x7523` 精确匹配 (CH340 / CH340G)
2. 设备描述包含 `CH340` / `CH341` / `USB-SERIAL` / `USB Serial` 任一关键字的串口

找不到时, auto 模式直接报错退出 (因为后面两步也跑不动);
其它模式仅打印提示, 不打断后续步骤。

跑 `--list-ports` 可枚举到当前所有可见串口,方便排查驱动或烧录板问题。

## 串口侧请求与期望应答

```text
>>> ESP01                                <<< ESP01R+OK
>>> ESP01+NETCONNECT?                    <<< ESP01R+NETCONNECT+OK
>>> ESP01+TIME                           <<< ESP01R+TIME+"YYYY-MM-DD HH:MM:SS"+WEEKDAY=N+EPOCH=seconds+TZ=+0800
>>> ESP01+WEATHER?                       <<< ESP01R+WEATHER+OK+CITY=HANGZHOU+...
>>> ESP01+MQTTCONNECT?                   <<< ESP01R+MQTTCONNECT+OK
>>> ESP01+MQTTPING                       <<< ESP01R+MQTTPING+OK
>>> ESP01+MQTTHEARTBEAT                  <<< ESP01R+MQTTHEARTBEAT+OK
>>> ESP01+MQTTCARD+...+TIME=2026-07-02_12:00:00   <<< ESP01R+MQTTCARD+OK
```

## loopback 端到端校验

PC 订阅 `nfc-attendance/<device-id>/{test,heartbeat,attendance}`, 然后通过
串口命令 ESP01 真正 publish, 校验 PC 是否能在订阅窗口内收到对应 JSON
payload(`deviceId` 与 `type` 与固件中 MQTT_CLIENT_ID 一致)。

## 烧录完串口无应答排查

`--mode probe` 是专门为此设计的诊断模式, 它不会断言失败, 会把 ESP01 上电
时吐的乱码 + 主动发的 `ESP01` / `AT` / `AT+GMR` 三个握手全部打印出来供分析。

`--mode serial` 与 `--mode loopback` / `--mode all` 现在会**自动 warmup**:
打开串口后会反复发 `ESP01\\r\\n`, 跳过固件启动阶段吐的 `BOOT` / `READY` /
boot ROM 乱码行, 直到拿到真正的 `ESP01R+OK` 才进入正式断言。这把"ESP 还没
ready 就有命令进来"的随机失败彻底屏蔽了。

> **架构变更提醒**: `ESP01+TIME` 与 `ESP01+WEATHER?` 现在改为经过
> MQTT Broker 后端处理 (见 [MQTT/ESP01-ATplus 模块通信手册.md](../../MQTT/ESP01-ATplus%20模块通信手册.md)
> §3.3 / §3.4)。要跑通这两条用例, 必须保证:
> 1. ESP01 已连接 WiFi 且 broker (`120.26.111.75:2095`) 可达;
> 2. broker 端 `MQTT/src/server.js` 已运行并能在 5s 内回响应。
> 否则会收到 `ESP01R+TIME+ERR+TIMEOUT` 或 `ESP01R+WEATHER+ERR+BROKER`。

常见根因排查顺序:

1. **ESP 仍在下载模式**
   - 现象: `--mode probe` 主动发 `ESP01` 永远 TIMEOUT, 但 `AT`/`AT+GMR` 也不会有响应
   - 修复: 把 ESP-01S 的 `GPIO0` 从 `GND` 拔掉, 再按一下复位键 / 断电上电一次,
     让模块从 bootloader 切回运行模式。
   - 注意: 部分烧录板的 DTR/RTS 自动复位电路在 PC 端打开串口时会触发一次,
     也可能把模块再拉回 bootloader。本脚本已经在 `open_serial()` 里显式把
     `DTR/RTS` 设为 `False`, 主动避开这个坑。

2. **波特率不一致**
   - 现象: 收到的字节全是乱码 (`b'\xe6\x97...'` 等)
   - 修复: 固件 `config.h` 里 `UART_BAUD 115200`, 调用时用 `-b 115200`。
     不要混用 74880 / 9600 等 boot rom 默认波特率。

3. **`Serial.println()` 行尾**
   - 现象: 接收端看到 `ESP01R+OK\r` 或 `ESP01R+OK\n`, 末尾有多余字符
   - 说明: Arduino-ESP8266 默认 `Serial.println()` 输出 `\r\n`, 与我们协议一致;
     不用调整。

4. **boot 期间阻塞**
   - 现象: 烧录完立即探, 第一次 `ESP01` 等 20s 仍超时; 但复位后再发就正常
   - 说明: 固件 `setup()` 里 `connectWifi()`(20s)+`syncTimeFromNtp()`(15s)
     会阻塞最多 35s。脚本默认 `--boot-wait 2.0` 等待乱码先吐完, 烧录完首轮
     握手可以加大到 `--boot-wait 3` 或直接多按一次复位。
   - 烧录后: 先按一下 ESP01S 烧录板上的 RESET 按键, 再发 `ESP01`, 此时通常 1s 内回 `ESP01R+OK`。

5. **USB CH340 驱动或接错线**
   - 现象: 根本枚举不到 `COMx`, 或 `CH340` 字样看不到
   - 修复: 换 USB 口 / 重装 CH340 驱动, 并用 `--list-ports` 确认 `1A86:7523`
     已枚举到。

## 查看 Broker 当前已连接设备

```powershell
curl http://120.26.111.75:2096/api/devices
curl http://120.26.111.75:2096/api/status
```

或者直接跑 `--mode http`, 脚本会依次拉取 `status / devices / events / attendance`。

## ESP01S 固件相关配置

见 `ESP01S/include/config.h`, 关键字段:

```c
#define MQTT_HOST     "120.26.111.75"
#define MQTT_PORT     2095
#define MQTT_CLIENT_ID "esp01s-nfc-001"
#define MQTT_TOPIC_PREFIX "nfc-attendance"
```

发布主题:

| 主题                                              | 触发指令             | payload type |
|---------------------------------------------------|----------------------|--------------|
| `nfc-attendance/<deviceId>/test`                  | `ESP01+MQTTPING`     | `test`       |
| `nfc-attendance/<deviceId>/heartbeat`             | `ESP01+MQTTHEARTBEAT`| `heartbeat`  |
| `nfc-attendance/<deviceId>/attendance`            | `ESP01+MQTTCARD+...` | `attendance` |
