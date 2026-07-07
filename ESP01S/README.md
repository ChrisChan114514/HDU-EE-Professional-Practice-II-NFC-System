# ESP01S enhanced AT firmware

本目录是 ESP-01S/ESP8266 的自定义固件工程。当前产品定位是“ESP01 类 AT 模块”：ESP01S 上电主动连接 WiFi，但业务数据由 STM32/PC 主控按需查询，模块不主动上报时间、天气等业务信息。

协议细节见 [ESP01类AT模块通信手册.md](ESP01%E7%B1%BBAT%E6%A8%A1%E5%9D%97%E9%80%9A%E4%BF%A1%E6%89%8B%E5%86%8C.md)。

## Default settings

| Item | Value |
| --- | --- |
| WiFi SSID | `cc` |
| WiFi password | `12345678` |
| UART baudrate | `115200` |
| Time zone | `UTC+8` |

## Implemented commands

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

Typical responses:

```text
ESP01R+OK
ESP01R+NETCONNECT+OK
ESP01R+TIME+"2026-07-02 11:30:45"+WEEKDAY=4+EPOCH=1782959445+TZ=+0800
ESP01R+WEATHER+OK+CITY=HANGZHOU+DATE=2026-07-02+WEEK=4+DAY=MODERATE_RAIN+NIGHT=LIGHT_RAIN+LOW=25+HIGH=29+UPDATE="2026-07-02 11:35:37"
ESP01R+MQTTCONNECT+OK
ESP01R+MQTTPING+OK
ESP01R+MQTTHEARTBEAT+OK
ESP01R+MQTTCARD+OK
```

## Build and upload

> **统一 conda 环境**: 整个 ESP01S 链路(烧录 + 串口测试 + MQTT 联调)全部使用
> `D:\Miniconda3\envs\esp8266` (Python 3.11, 已就位 `pio` / `platformio` /
> `pyserial` / `paho-mqtt` / `requests`)。
>
> 任何 `pio` / `python` 命令前都必须先 `conda activate esp8266`, 否则会落到
> 系统其它 Python 上找不到 CLI。

```powershell
conda activate esp8266
cd D:\STM32Project\202607NFC\ESP01S

# 1) 仅编译 (不烧)
pio run -e esp01_1m

# 2) 编译 + 上传到 ESP-01S
pio run -t upload -e esp01_1m --upload-port COM17
```

If the port changes, replace `COM17` with the current CH340 port.

If `pio` says "无法识别为 cmdlet", run `where pio` while the env is activated. If
nothing shows, re-install with `conda activate esp8266 && python -m pip install -U platformio`.

## ESP-01S flashing mode

The small button on the current ESP PROG board behaves like reset. To upload firmware, pull `GPIO0` to `GND`, reset/power-cycle the module, then run the upload command. After upload, disconnect `GPIO0` from `GND` and reset again to run the firmware.

## PC serial smoke test

仍在同一个 `esp8266` conda 环境里跑 (Python + pyserial + paho-mqtt 都已在其中):

```powershell
conda activate esp8266
cd D:\STM32Project\202607NFC\ESP01S\pyserialTest
python .\esp01_at_test.py            # auto 模式, 自动扫 CH340 并按 broker → http → serial → loopback 跑
```

更多细节见 [pyserialTest/README.md](pyserialTest/README.md)。
