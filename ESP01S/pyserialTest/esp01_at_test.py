"""
ESP01 + MQTT 联通性测试脚本

按 --mode 选择运行模式:

  serial  - 仅通过串口探测 ESP01S 应答(无需联网)
  broker  - 仅从本机直接连接 120.26.111.75:2095 验证 Broker 联通(无需 ESP01)
  loopback- 订阅 ESP01 即将发布的主题,然后通过串口触发 ESP01 发布,验证 ESP01 → Broker → PC 端到端
  http    - 探测 Web Console HTTP API 联通性
  probe   - 仅做 ESP01 串口握手诊断(主动探测 ESP01 + AT + AT+GMR + AT+RST, 不做断言)
  all     - 串口用例 + broker + loopback + http
  auto    - 先 broker + http, 然后自动扫描 CH340 串口跑 serial, 最后 loopback(默认)

示例:
    python esp01_at_test.py                      # auto 模式, 无需任何参数
    python esp01_at_test.py --mode probe        # 串口诊断模式, 用于排查 烧录后无应答 / 模式不对 等
    python esp01_at_test.py --mode broker
    python esp01_at_test.py --mode loopback -p COM17 -b 115200
    python esp01_at_test.py --mode all      -p COM17 -b 115200
    python esp01_at_test.py --mode http     --broker-host 120.26.111.75 --broker-web-port 2096

默认 auto 模式专为 ESP01S 上线调试设计:
  1) MQTT Broker 与 Web Console 联通性自检
  2) 自动扫描 CH340 USB-Serial(VID=1A86 PID=7523)找到 ESP01 串口
  3) 串口执行全部 ESP01 AT 指令用例
  4) ESP01 → Broker → PC loopback 端到端

重要烧录提示 (ESP-01S 下载模式 ↔ 运行模式):
  - 烧录: GPIO0 接 GND, 然后复位或断电上电
  - 烧录完: 断开 GPIO0 ↔ GND, 再次复位, ESP01S 才进入运行模式, 才会响应 ESP01 指令
  - 不少 CH340 烧录板的 DTR/RTS 会自动控制 GPIO0/RESET, 此时 pyserial.Serial 打开串口时
    默认会把 DTR/RTS 拉高, 可能把模块再拉回 bootloader。脚本默认已经把 DTR/RTS 设为 False
    以避免再次复位模块。
"""

import argparse
import json
import re
import socket
import sys
import time
import uuid
from collections import defaultdict

import serial
from serial.tools import list_ports

try:
    import paho.mqtt.client as mqtt
except ImportError:
    paho = None
    mqtt = None

try:
    import requests
except ImportError:
    requests = None


# 默认 MQTT 与 Web Console 部署地址
DEFAULT_MQTT_HOST = "120.26.111.75"
DEFAULT_MQTT_PORT = 2095
DEFAULT_WEB_HOST = "120.26.111.75"
DEFAULT_WEB_PORT = 2096

# 默认与 ESP01S 固件对齐(见 ESP01S/include/config.h)
DEFAULT_DEVICE_ID = "esp01s-nfc-001"
TOPIC_TEST = "test"
TOPIC_HEARTBEAT = "heartbeat"
TOPIC_ATTENDANCE = "attendance"
TOPIC_PREFIX = "nfc-attendance"
ATTENDANCE_TOPIC_RE = re.compile(
    rf"^{re.escape(TOPIC_PREFIX)}/([^/]+)/{TOPIC_ATTENDANCE}$"
)

# CH340 USB-Serial 默认 VID/PID(常见 ESP-01S 烧录器为 CH340)
DEFAULT_VID = 0x1A86
DEFAULT_PID = 0x7523
DEFAULT_CH340_KEYWORDS = ("CH340", "CH341", "USB-SERIAL", "USB Serial")


TIME_RE = re.compile(
    r'^ESP01R\+TIME\+"\d{4}-\d{2}-\d{2} \d{2}:\d{2}:\d{2}"'
    r"\+WEEKDAY=[1-7]\+EPOCH=\d+\+TZ=\+0800$"
)

WEATHER_RE = re.compile(
    r"^ESP01R\+WEATHER\+OK\+CITY=HANGZHOU"
    r"\+DATE=\d{4}-\d{2}-\d{2}"
    r"\+WEEK=[1-7]"
    r"\+DAY=[A-Z_]+"
    r"\+NIGHT=[A-Z_]+"
    r"\+LOW=-?\d+"
    r"\+HIGH=-?\d+"
    r'\+UPDATE="\d{4}-\d{2}-\d{2} \d{2}:\d{2}:\d{2}"$'
)


# ============================================================
# 串口自动扫描: VID/PID 优先, 关键字降级匹配
# ============================================================

def detect_serial_port(vid: int = DEFAULT_VID, pid: int = DEFAULT_PID,
                       keywords=DEFAULT_CH340_KEYWORDS) -> str | None:
    """
    在所有可枚举串口中查找 CH340(或兼容) 设备。
    优先按 vid/pid 匹配, 其次按设备描述/名称包含关键字。
    返回 'COMx' 或 None。
    """
    candidates = []
    for p in list_ports.comports():
        desc = (p.description or "") + " " + (p.device or "")
        vid_match = (p.vid is not None and p.vid == vid
                     and p.pid is not None and p.pid == pid)
        kw_match = any(k.lower() in desc.lower() for k in keywords)
        candidates.append((vid_match, kw_match, p))

    # 1) VID/PID 精确匹配
    for vid_match, kw_match, p in candidates:
        if vid_match:
            return p.device
    # 2) 关键字匹配
    for vid_match, kw_match, p in candidates:
        if kw_match:
            return p.device
    return None


def list_serial_ports() -> list[str]:
    """列出当前所有串口设备, 用于 --list-ports 自检。"""
    out = []
    for p in list_ports.comports():
        vid = f"0x{p.vid:04X}" if p.vid is not None else "----"
        pid = f"0x{p.pid:04X}" if p.pid is not None else "----"
        out.append(f"{p.device:>6}  {vid}:{pid}  {p.description}")
    return out


# ============================================================
# 串口子测试: 不依赖网络, 仅验证 ESP01 本地应答
# ============================================================

def read_response(port: serial.Serial, timeout: float) -> str:
    """读取一行有效应答, 自动跳过 ESP8266 boot ROM 乱码 (74880 波特率下
    在 115200 看到的垃圾字符). 只返回以 ESP01R 开头的行或经典 AT 应答."""
    deadline = time.monotonic() + timeout
    skipped = 0
    while time.monotonic() < deadline:
        raw = port.readline()
        if not raw:
            continue
        try:
            line = raw.decode("utf-8", errors="replace").strip()
        except Exception:
            continue
        if not line:
            continue

        # 有效行: ESP01R 开头 或 经典 AT 应答
        if line.startswith("ESP01R") or line.startswith("AT") or line in ("OK", "ERROR", "ready"):
            return line

        # 乱码行: 跳过并计数
        skipped += 1
        if skipped <= 3:
            # 截断打印, 避免刷屏
            preview = line[:50] + ("..." if len(line) > 50 else "")
            print(f"[boot skip] {preview}")

    raise TimeoutError(f"no valid response before timeout ({skipped} garbage lines skipped)")


def drain_serial(port: serial.Serial, seconds: float) -> list[str]:
    """打开串口后, 单纯读 N 秒, 把 ESP01 上电期间可能吐的字符收掉, 仅用于诊断.
    普通用例不调用此函数."""
    lines = []
    deadline = time.monotonic() + seconds
    while time.monotonic() < deadline:
        raw = port.readline()
        if not raw:
            continue
        line = raw.decode("utf-8", errors="replace").strip()
        if line:
            lines.append(line)
    return lines


def send_and_expect(port: serial.Serial, command: str, expected, timeout: float) -> bool:
    """发送指令并等待有效应答. 自动跳过 boot 乱码.
    若超时则重发一次(防止指令在 ESP 启动阶段被丢弃)."""
    for attempt in (1, 2):
        if attempt == 2:
            print(f"[retry] re-sending after timeout...")
        port.reset_input_buffer()
        print(f">>> {command}")
        port.write((command + "\r\n").encode("ascii"))
        port.flush()
        try:
            line = read_response(port, timeout if attempt == 1 else min(timeout, 10.0))
        except TimeoutError as e:
            if attempt == 1:
                continue  # 重试一次
            print(f"<<< TIMEOUT: {e}")
            print("FAIL")
            return False

        print(f"<<< {line}")

        if isinstance(expected, str):
            ok = line == expected
        else:
            ok = bool(expected.match(line))

        print("OK" if ok else "FAIL")
        return ok

    return False


def open_serial(port: str, baud: int) -> serial.Serial:
    """打开 ESP01 串口, 关掉 DTR/RTS 避免 CH340 自动复位.
    CH340 在 Windows 上打开瞬间仍可能产生脉冲导致 ESP8266 复位,
    因此打开后短暂 drain 再清缓冲, 后续 send_and_expect 会自行跳过残余乱码."""
    ser = serial.Serial(port, baud, timeout=0.2, write_timeout=2,
                        rtscts=False, dsrdtr=False)
    ser.dtr = False
    ser.rts = False
    # CH340 打开瞬间可能已触发一次复位, 给 0.5s 让 boot ROM 输出吐完
    time.sleep(0.5)
    ser.reset_input_buffer()
    ser.reset_output_buffer()
    return ser


def drain_boot(port: serial.Serial, seconds: float = 1.5) -> list[str]:
    """读出 ESP01 上电阶段可能吐出的乱码 (ets_main.c / boot rom / NTP 等)。
    返回所有非空行的列表, 供调用者自行判断是否需要打印。
    """
    lines = []
    deadline = time.monotonic() + seconds
    while time.monotonic() < deadline:
        try:
            raw = port.readline()
        except Exception:
            break
        if not raw:
            continue
        try:
            line = raw.decode("utf-8", errors="replace").strip()
        except Exception:
            line = repr(raw)
        if line:
            lines.append(line)
    return lines


def run_serial_tests(args, port: str | None = None, baud: int | None = None,
                     timeout: float | None = None) -> int:
    tests = [
        ("ESP01", "ESP01R+OK"),
        ("ESP01+NETCONNECT?", "ESP01R+NETCONNECT+OK"),
        ("ESP01+TIME", TIME_RE),
        ("ESP01+WEATHER?", WEATHER_RE),
        ("ESP01+MQTTCONNECT?", "ESP01R+MQTTCONNECT+OK"),
        ("ESP01+MQTTPING", "ESP01R+MQTTPING+OK"),
        ("ESP01+MQTTHEARTBEAT", "ESP01R+MQTTHEARTBEAT+OK"),
        (
            "ESP01+MQTTCARD+CARDID=000001+UID=A1B2C3D4+NAME=DEMO+MODE=IN+TIME=2026-07-02_12:00:00",
            "ESP01R+MQTTCARD+OK",
        ),
    ]

    p = port if port else args.port
    b = baud if baud else args.baud
    to = timeout if timeout is not None else args.timeout
    print(f"[serial] port={p} baud={b} timeout={to}s")
    with open_serial(p, b) as ser:
        passed = 0
        for command, expected in tests:
            if send_and_expect(ser, command, expected, to):
                passed += 1
            else:
                return 1

    print(f"Passed {passed}/{len(tests)} serial tests")
    return 0


def run_serial_probe(args, port: str | None = None, baud: int | None = None) -> int:
    """串口握手诊断模式: 不做断言, 只把 ESP01 真的吐了什么 + 我们发了什么打出来。
    用于排查:
      - 烧录后无应答: 可能是仍在下载模式 (GPIO0 未断开)
      - 波特率/帧格式不对
      - DTR/RTS 自动复位干扰
    """
    p = port if port else args.port
    b = baud if baud else args.baud
    boot_wait = max(0.0, args.boot_wait)
    print(f"[probe] port={p} baud={b} boot_wait={boot_wait}s")
    print(f"[probe] 打开串口前确认 GPIO0 已断开, ESP01 已复位/上电.\n")

    with open_serial(p, b) as ser:
        # 直接发指令, 不等 boot

        # 2) 主动尝试三种握手: 自定义协议 + AT + AT+GMR
        probes = [
            ("ESP01", "自定义 ESP01 协议 (烧录我们固件后的应答)"),
            ("AT", "经典 AT 应答 (模块空闲态)"),
            ("AT+GMR", "查询固件版本 (验证 ESP-AT 是否还有效)"),
        ]
        for cmd, desc in probes:
            print(f"\n[probe] >>> {cmd}    # {desc}")
            ser.write((cmd + "\r\n").encode("ascii"))
            ser.flush()
            try:
                line = read_response(ser, args.timeout)
                print(f"[probe] <<< {line}")
            except TimeoutError:
                print(f"[probe] <<< TIMEOUT ({args.timeout}s)")
                ser.reset_input_buffer()

        # 3) 监听 1s 是否有后续自发输出
        late = drain_boot(ser, 1.0)
        if late:
            print("\n[probe] 后续自发输出:")
            for ln in late:
                print(f"        {ln}")
    return 0


# ============================================================
# 1. TCP 端口探活
# ============================================================

def probe_tcp(host: str, port: int, timeout: float = 5.0) -> bool:
    """直接 TCP 连接测试, 用于确认端口可达。"""
    print(f"[tcp] connecting {host}:{port} ...")
    s = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    s.settimeout(timeout)
    t0 = time.time()
    try:
        s.connect((host, port))
        print(f"[tcp] OK ({time.time() - t0:.3f}s)")
        return True
    except OSError as e:
        print(f"[tcp] FAIL: {e}")
        return False
    finally:
        s.close()


# ============================================================
# 2. 直接对接 Broker 的 MQTT 联通测试
#    独立于 ESP01, 用于验证 120.26.111.75:2095 服务可用
# ============================================================

def _require_paho():
    if mqtt is None:
        print("[broker] paho-mqtt not installed; run: pip install paho-mqtt")
        return False
    return True


def probe_broker(host: str, port: int, timeout: float = 8.0) -> bool:
    """
    不依赖 ESP01: 本机直接以 MQTT 客户端连接 Broker,
    订阅 nfc-attendance/+/+, 自行 publish 一条测试消息,
    再确认能否收到 broker 回环 / 在线设备数量。
    """
    if not _require_paho():
        return False
    if not probe_tcp(host, port, timeout=timeout):
        return False

    client_id = f"probe-{uuid.uuid4().hex[:8]}"
    state = {"conn_rc": None, "rcv": [], "connected_at": None}

    client = mqtt.Client(
        mqtt.CallbackAPIVersion.VERSION2,
        client_id=client_id,
        clean_session=True,
    )

    def on_connect(c, userdata, flags, reason, properties=None):
        state["conn_rc"] = reason
        state["connected_at"] = time.time()
        print(f"[broker] CONNACK reason_code={reason}")
        c.subscribe(f"{TOPIC_PREFIX}/+/+", qos=0)
        print(f"[broker] subscribed {TOPIC_PREFIX}/+/+")

    def on_message(c, userdata, msg):
        try:
            payload = msg.payload.decode("utf-8", errors="replace")
        except Exception:
            payload = repr(msg.payload)
        state["rcv"].append((msg.topic, payload))
        if len(state["rcv"]) <= 8:
            print(f"[broker] recv {msg.topic} -> {payload[:120]}")

    client.on_connect = on_connect
    client.on_message = on_message

    print(f"[broker] connecting mqtt://{host}:{port} client_id={client_id}")
    try:
        client.connect(host, port, keepalive=15)
    except OSError as e:
        print(f"[broker] connect failed: {e}")
        return False

    client.loop_start()

    # 等 CONNACK
    t_deadline = time.time() + timeout
    while state["conn_rc"] is None and time.time() < t_deadline:
        time.sleep(0.1)
    if state["conn_rc"] is None:
        print("[broker] no CONNACK in time")
        client.loop_stop()
        client.disconnect()
        return False
    if state["conn_rc"] != 0:
        print(f"[broker] CONNACK rejected reason_code={state['conn_rc']}")
        client.loop_stop()
        client.disconnect()
        return False

    # 自行发布一条 probe, 验证 broker 接受 publish
    test_payload = json.dumps({
        "deviceId": client_id,
        "type": "test",
        "message": "pc-loopback-probe",
        "uptimeMs": int(time.time() * 1000),
    })
    info = client.publish(
        f"{TOPIC_PREFIX}/{client_id}/{TOPIC_TEST}", test_payload, qos=0)
    info.wait_for_publish(timeout=timeout)
    print(f"[broker] self-published rc={info.rc if hasattr(info, 'rc') else 'n/a'}")

    # 留时间让 loopback 回到自己手里
    time.sleep(2.0)

    client.loop_stop()
    client.disconnect()

    loopback = [t for t in state["rcv"] if t[0].endswith(f"/{TOPIC_TEST}") and client_id in t[0]]
    if loopback:
        print(f"[broker] loopback OK ({len(loopback)} self msgs)")
    else:
        print("[broker] loopback MISS (broker may not echo own publishes to self)")
    # broker 不一定回环给自己, 这只是一个参考信号
    return True


# ============================================================
# 2.5 PC-side 模拟固件发请求, 不依赖 ESP01 烧录.
#
# 这一组只在 broker 已经部署新版 server.js 之后才需要;
# ESP01 固件还在旧版时, ESP01+TIME 仍会返回 ERR+NTP, 这与 broker 无关.
# ============================================================

def probe_backend(host: str, port: int, device_id: str, timeout: float = 8.0) -> bool:
    """模拟固件向 broker 发 request/time 与 request/weather, 等 broker 回响应.
    用于独立验证 broker 的 MQTT 请求/响应是否打通."""
    if not _require_paho():
        return False

    received = {"time": None, "weather": None}

    client = mqtt.Client(
        mqtt.CallbackAPIVersion.VERSION2,
        client_id=f"pc-backend-{uuid.uuid4().hex[:8]}",
        clean_session=True,
    )

    def on_connect(c, userdata, flags, reason, properties=None):
        if reason == 0:
            c.subscribe(f"{TOPIC_PREFIX}/{device_id}/response/+", qos=0)
            print(f"[backend] subscribed {TOPIC_PREFIX}/{device_id}/response/+")

    def on_message(c, userdata, msg):
        try:
            text = msg.payload.decode("utf-8", errors="replace")
        except Exception:
            text = repr(msg.payload)
        try:
            data = json.loads(text)
        except Exception:
            data = {"raw": text, "parseError": True}
        if msg.topic.endswith("/response/time"):
            received["time"] = data
            print(f"[backend] recv {msg.topic} -> {json.dumps(data)[:160]}")
        elif msg.topic.endswith("/response/weather"):
            received["weather"] = data
            print(f"[backend] recv {msg.topic} -> {json.dumps(data)[:160]}")

    client.on_connect = on_connect
    client.on_message = on_message

    print(f"[backend] device_id={device_id} broker={host}:{port} timeout={timeout}s")
    try:
        client.connect(host, port, keepalive=15)
    except OSError as e:
        print(f"[backend] connect failed: {e}")
        return False
    client.loop_start()
    time.sleep(0.6)  # 等订阅生效

    # 用唯一 device_id 提交两组请求, broker 端拿到 requestId 不会与 ESP01 串扰
    rid_time = uuid.uuid4().hex[:8]
    rid_weather = uuid.uuid4().hex[:8]
    payload_time = json.dumps({
        "requestId": rid_time,
        "deviceId": device_id,
        "uptimeMs": int(time.time() * 1000),
    })
    payload_weather = json.dumps({
        "requestId": rid_weather,
        "deviceId": device_id,
        "uptimeMs": int(time.time() * 1000),
    })

    client.publish(f"{TOPIC_PREFIX}/{device_id}/request/time", payload_time, qos=0)
    print(f"[backend] -> request/time  requestId={rid_time}")
    client.publish(f"{TOPIC_PREFIX}/{device_id}/request/weather", payload_weather, qos=0)
    print(f"[backend] -> request/weather  requestId={rid_weather}")

    deadline = time.time() + timeout
    while time.time() < deadline and not (received["time"] and received["weather"]):
        time.sleep(0.1)

    client.loop_stop()
    client.disconnect()

    ok = True
    if received["time"] is None:
        print(f"[backend] time TIMEOUT (broker {timeout}s 内未回 response/time)")
        ok = False
    elif received["time"].get("ok"):
        iso = received["time"].get("iso", "?")
        epoch = received["time"].get("epoch", "?")
        tz = received["time"].get("tz", "?")
        print(f"[backend] time  OK iso={iso} epoch={epoch} tz={tz}")
    else:
        print(f"[backend] time  FAIL err={received['time'].get('err', '?')}")
        ok = False

    if received["weather"] is None:
        print(f"[backend] weather TIMEOUT (broker {timeout}s 内未回 response/weather)")
        ok = False
    elif received["weather"].get("ok"):
        cached = "cached" if received["weather"].get("cached") else "fresh"
        print(f"[backend] weather OK city={received['weather'].get('city')} "
              f"day={received['weather'].get('dayCode')} "
              f"night={received['weather'].get('nightCode')} "
              f"low={received['weather'].get('low')} "
              f"high={received['weather'].get('high')} "
              f"({cached})")
    else:
        print(f"[backend] weather FAIL err={received['weather'].get('err', '?')}")
        ok = False

    return ok


# ============================================================
# 3. ESP01 -> Broker -> PC loopback 端到端测试
# ============================================================

def _collect_loopback(host, port, device_id, expected_topic, payload_check,
                      window_s: float):
    """
    在 window_s 秒内订阅 nfc-attendance/<device_id>/<expected_topic>,
    收到的每条消息逐个进入 payload_check(topic, payload_str) -> bool。
    """
    if not _require_paho():
        return None, None

    captured = []

    client = mqtt.Client(
        mqtt.CallbackAPIVersion.VERSION2,
        client_id=f"loopback-{uuid.uuid4().hex[:8]}",
        clean_session=True,
    )

    def on_connect(c, userdata, flags, reason, properties=None):
        c.subscribe(f"{TOPIC_PREFIX}/{device_id}/{expected_topic}", qos=0)

    def on_message(c, userdata, msg):
        try:
            payload = msg.payload.decode("utf-8", errors="replace")
        except Exception:
            payload = repr(msg.payload)
        captured.append((msg.topic, payload))

    client.on_connect = on_connect
    client.on_message = on_message

    client.connect(host, port, keepalive=15)
    client.loop_start()
    time.sleep(0.5)  # 等订阅建立
    return client, captured


def run_loopback_test(args, port: str | None = None, baud: int | None = None,
                      timeout: float | None = None) -> int:
    """
    ESP01 -> Broker -> PC 端到端:
    1) PC 先订阅 ESP01 即将发布的 topic
    2) 通过串口通知 ESP01 发布
    3) 在订阅窗口内收到对应消息
    """
    if not _require_paho():
        return 1

    captures = []
    p = port if port else args.port
    b = baud if baud else args.baud
    to = timeout if timeout is not None else args.timeout
    print(f"[loopback] port={p} baud={b}")

    def make_loopback(expected_topic, payload_check):
        def run(serial_port: serial.Serial):
            client = mqtt.Client(
                mqtt.CallbackAPIVersion.VERSION2,
                client_id=f"loopback-{uuid.uuid4().hex[:8]}",
                clean_session=True,
            )
            local = []

            def on_connect(c, userdata, flags, reason, properties=None):
                c.subscribe(
                    f"{TOPIC_PREFIX}/{args.device_id}/{expected_topic}", qos=0)
                print(
                    f"[loopback] subscribed {TOPIC_PREFIX}/{args.device_id}/{expected_topic}")

            def on_message(c, userdata, msg):
                try:
                    payload = msg.payload.decode("utf-8", errors="replace")
                except Exception:
                    payload = repr(msg.payload)
                local.append((msg.topic, payload))
                print(f"[loopback] recv {msg.topic} -> {payload[:160]}")

            client.on_connect = on_connect
            client.on_message = on_message
            client.connect(args.broker_host, args.broker_port, keepalive=15)
            client.loop_start()
            time.sleep(0.6)

            # 指令 → (命令字串, 预期 ESP01 应答字串)
            cmd_map = {
                TOPIC_TEST: ("ESP01+MQTTPING", "ESP01R+MQTTPING+OK"),
                TOPIC_HEARTBEAT: ("ESP01+MQTTHEARTBEAT", "ESP01R+MQTTHEARTBEAT+OK"),
                TOPIC_ATTENDANCE: (
                    "ESP01+MQTTCARD+CARDID=000001+UID=A1B2C3D4+NAME=DEMO"
                    "+MODE=IN+TIME=2026-07-02_12:00:00",
                    "ESP01R+MQTTCARD+OK",
                ),
            }
            command, expected_serial = cmd_map[expected_topic]
            ok_at = send_and_expect(serial_port, command, expected_serial, to)
            print(f"[loopback] serial side {'OK' if ok_at else 'FAIL'}")

            # 留订阅窗口等回环
            window_deadline = time.time() + args.loopback_window
            while time.time() < window_deadline:
                time.sleep(0.1)

            client.loop_stop()
            client.disconnect()

            # 校验收到的消息
            matched = [m for m in local if m[0].endswith(f"/{expected_topic}")]
            passed = bool(matched) and (payload_check is None or any(
                payload_check(t, p) for t, p in matched))
            captures.append({
                "topic": expected_topic,
                "got": len(matched),
                "ok": passed,
            })
            return passed
        return run

    # 三类消息的最小校验
    def check_test(topic, payload):
        try:
            j = json.loads(payload)
        except Exception:
            return False
        return j.get("type") == "test" and j.get("deviceId") == args.device_id

    def check_heartbeat(topic, payload):
        try:
            j = json.loads(payload)
        except Exception:
            return False
        return j.get("type") == "heartbeat" and j.get("deviceId") == args.device_id

    def check_attendance(topic, payload):
        try:
            j = json.loads(payload)
        except Exception:
            return False
        return (
            j.get("type") == "attendance"
            and j.get("deviceId") == args.device_id
            and j.get("cardId") == "000001"
            and j.get("mode") == "IN"
        )

    plan = [
        (TOPIC_TEST, None if args.no_payload_check else check_test),
        (TOPIC_HEARTBEAT, None if args.no_payload_check else check_heartbeat),
        (TOPIC_ATTENDANCE, None if args.no_payload_check else check_attendance),
    ]

    with open_serial(p, b) as port:
        all_ok = True
        for topic, check in plan:
            runner = make_loopback(topic, check)
            ok = runner(port)
            all_ok = all_ok and ok

    print("---")
    for c in captures:
        print(f"[loopback] {c['topic']}: got {c['got']} {'OK' if c['ok'] else 'FAIL'}")
    return 0 if all_ok else 2


# ============================================================
# 4. Web Console HTTP API 探活
# ============================================================

def probe_http_api(host: str, port: int, timeout: float = 5.0) -> bool:
    if requests is None:
        print("[http] requests module not installed; run: pip install requests")
        return False
    base = f"http://{host}:{port}"
    paths = [
        "/api/status",
        "/api/devices",
        "/api/events",
        "/api/attendance",
        "/api/requests",
    ]
    ok = True
    for p in paths:
        url = base + p
        t0 = time.time()
        try:
            r = requests.get(url, timeout=timeout)
            dt = (time.time() - t0) * 1000
            if r.status_code == 200:
                preview = r.text[:140].replace("\n", " ")
                print(f"[http] GET {url} 200 ({dt:.0f} ms)  {preview}...")
                ok = ok and True
                if p == "/api/requests":
                    # 打印最近 1 条 request 的 requestId/cmd/ok/err/responsePayload
                    try:
                        arr = r.json()
                    except Exception:
                        arr = []
                    if isinstance(arr, list) and arr:
                        last = arr[0]
                        print(f"[http] latest request: cmd={last.get('command')} "
                              f"deviceId={last.get('deviceId')} "
                              f"requestId={last.get('requestId')}")
                        rp = last.get("responsePayload") or {}
                        if not rp.get("ok", False):
                            print(f"[http]   response err={rp.get('err')}  raw={json.dumps(rp)[:200]}")
                        else:
                            print(f"[http]   response ok={rp.get('ok')}  "
                                  f"data={json.dumps({k: rp.get(k) for k in ('city','dayCode','nightCode','low','high') if k in rp})[:200]}")
            else:
                print(f"[http] GET {url} {r.status_code}")
                ok = False
        except Exception as e:
            print(f"[http] GET {url} FAILED: {e}")
            ok = False
    return ok


# ============================================================
# 入口
# ============================================================

def main() -> int:
    parser = argparse.ArgumentParser(
        description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter,
    )
    parser.add_argument(
        "--mode",
        choices=["serial", "broker", "backend", "loopback", "http",
                 "probe", "all", "auto"],
        default="auto",
        help=("运行模式. auto = broker + http + (自动扫描CH340后)serial + loopback; "
              "all = serial + broker + loopback + http; "
              "probe 仅做串口握手诊断; "
              "backend 用 PC 模拟 ESP01 向 broker 发 request/{time,weather}, "
              "不依赖 ESP01 烧固件. "
              "其余单独一项."),
    )
    parser.add_argument(
        "-p", "--port", default=None,
        help=("ESP01 串口. 不传将自动扫描 CH340(VID=0x1A86 PID=0x7523); "
              "扫不到则报错退出."),
    )
    parser.add_argument("-b", "--baud", type=int, default=115200,
                        help="ESP01 串口波特率")
    parser.add_argument("-t", "--timeout", type=float, default=30.0,
                        help=("ESP01 单条指令响应超时(秒), 也用于 MQTT/HTTP. "
                              "默认 30s 是因为首次握手要等 setup() 中 connectWifi(20s) + "
                              "syncTimeFromNtp(15s) 跑完, 默认 20s 在 wifi 不通时会误判失败."))
    parser.add_argument("--boot-wait", type=float, default=0.0,
                        help="(已废弃) 不再等待启动, 串口打开后立即发指令")
    parser.add_argument("--broker-host", default=DEFAULT_MQTT_HOST,
                        help="MQTT Broker 主机")
    parser.add_argument("--broker-port", type=int, default=DEFAULT_MQTT_PORT,
                        help="MQTT Broker 端口")
    parser.add_argument("--broker-web-host", default=DEFAULT_WEB_HOST,
                        help="Web Console HTTP 主机")
    parser.add_argument("--broker-web-port", type=int, default=DEFAULT_WEB_PORT,
                        help="Web Console HTTP 端口")
    parser.add_argument("--device-id", default=DEFAULT_DEVICE_ID,
                        help="ESP01 设备 ID, 与固件 config.h 对齐")
    parser.add_argument("--loopback-window", type=float, default=8.0,
                        help="loopback 模式下 PC 端订阅等待秒数")
    parser.add_argument("--no-payload-check", action="store_true",
                        help="关闭 payload 内容检查, 只校验是否收到消息")
    parser.add_argument("--list-ports", action="store_true",
                        help="只列出当前可识别的串口设备并退出")
    parser.add_argument("--skip-broker", action="store_true",
                        help="auto 模式下跳过 broker 与 http 自检, 直接走串口")
    args = parser.parse_args()

    if args.list_ports:
        ports = list_serial_ports()
        if not ports:
            print("[ports] no serial ports detected")
            return 1
        print(f"[ports] {len(ports)} device(s):")
        for line in ports:
            print(f"  {line}")
        return 0

    rc = 0
    need_serial = args.mode in ("serial", "loopback", "probe", "all", "auto")

    # ----- 步骤 0: 解析串口(用户传入或自动扫描) -----
    serial_port = None
    if need_serial:
        if args.port:
            serial_port = args.port
            print(f"[port] user specified: {serial_port}")
        else:
            print("[port] auto-detecting CH340 (VID=0x1A86 PID=0x7523) ...")
            for line in list_serial_ports():
                print(f"        {line}")
            serial_port = detect_serial_port()
            if serial_port is None:
                print("[port] CH340 not found.")
                print("       提示: 用 --list-ports 查看当前枚举到的串口;"
                      "若在 ESP01 上没有看到 CH340/USB-SERIAL, 先确认固件烧录板"
                      "或 USB 转串口模块已插入并装好驱动, 再重新跑.")
                if args.mode == "auto":
                    print("[auto] 因找不到 CH340, 终止流程.")
                    return 1
                # 其它模式下用户没指定端口, 但他只要求 broker/http 不会进这里
            else:
                print(f"[port] detected: {serial_port}")

    # ----- 步骤 1: probe 单独走 probe 流程(不做断言) -----
    if args.mode == "probe":
        if serial_port is None:
            print("[probe] skipped (no port)")
            return 1
        print("==== probe ====")
        rc = rc or run_serial_probe(args, port=serial_port)
        return rc

    # ----- 步骤 2: MQTT Broker 联通自检 -----
    if args.mode in ("broker", "all", "auto") and not args.skip_broker:
        print("==== broker ====")
        ok = probe_broker(args.broker_host, args.broker_port, timeout=args.timeout)
        rc = rc or (0 if ok else 1)

    # ----- 步骤 3: Web Console HTTP 自检 -----
    if args.mode in ("http", "all", "auto") and not args.skip_broker:
        print("==== http ====")
        ok = probe_http_api(args.broker_web_host, args.broker_web_port,
                            timeout=args.timeout)
        rc = rc or (0 if ok else 1)

    # ----- 步骤 4: 串口 ESP01 AT 用例 -----
    if args.mode in ("serial", "all", "auto"):
        if serial_port is None:
            print("[serial] skipped (no port)")
        else:
            print("==== serial ====")
            rc = rc or run_serial_tests(args, port=serial_port)

    # ----- 步骤 5: ESP01 -> Broker -> PC loopback -----
    if args.mode in ("loopback", "all", "auto"):
        if serial_port is None:
            print("[loopback] skipped (no port)")
        else:
            print("==== loopback ====")
            rc = rc or run_loopback_test(args, port=serial_port)

    # ----- 步骤 6: PC 模拟 ESP01 发 request/time + request/weather -----
    # 用 unique device_id, 不会和 ESP01 真实请求撞 requestId.
    if args.mode == "backend":
        print("==== backend ====")
        backend_id = f"pc-probe-{uuid.uuid4().hex[:6]}"
        ok = probe_backend(args.broker_host, args.broker_port,
                           device_id=backend_id, timeout=args.timeout)
        rc = rc or (0 if ok else 1)
        return rc

    return rc


if __name__ == "__main__":
    sys.exit(main())
