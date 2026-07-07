require("dotenv").config();

const http = require("http");
const https = require("https");
const net = require("net");
const path = require("path");

const aedes = require("aedes")();
const cors = require("cors");
const express = require("express");
const { Server } = require("socket.io");

const MQTT_PORT = Number(process.env.MQTT_PORT || 2095);
const WEB_PORT = Number(process.env.WEB_PORT || 2096);
const MQTT_HOST = process.env.MQTT_HOST || "0.0.0.0";
const MQTT_TOPIC_PREFIX = process.env.MQTT_TOPIC_PREFIX || "nfc-attendance";

const AMAP_WEB_KEY = process.env.AMAP_WEB_KEY || "";
const AMAP_CITY_ADCODE = process.env.AMAP_CITY_ADCODE || "330100";
const AMAP_CITY_LABEL = process.env.AMAP_CITY_LABEL || "HANGZHOU";
const AMAP_WEATHER_HOST = process.env.AMAP_WEATHER_HOST || "restapi.amap.com";
const AMAP_WEATHER_PATH = process.env.AMAP_WEATHER_PATH || "/v3/weather/weatherInfo";
const WEATHER_CACHE_MS = Number(process.env.WEATHER_CACHE_MS || 600000);
const WEATHER_HTTP_TIMEOUT_MS = Number(process.env.WEATHER_HTTP_TIMEOUT_MS || 8000);

const TZ_OFFSET_HOURS = Number(process.env.TZ_OFFSET_HOURS || 8);

const MAX_EVENTS = 200;
const MAX_ATTENDANCE = 500;
const MAX_REQUESTS = 200;

const startedAt = new Date();
const devices = new Map();
const events = [];
const attendance = [];
const requests = [];

const app = express();
const webServer = http.createServer(app);
const io = new Server(webServer, {
  cors: {
    origin: "*"
  }
});

// ============================================================
// 时间工具: 服务器端取北京时间 + 序列化
// ============================================================

function nowIso() {
  return new Date().toISOString();
}

/** 返回当前北京时间 (UTC+8) 的 tm 结构. */
function nowBeijing() {
  const utcMs = Date.now() + TZ_OFFSET_HOURS * 3600 * 1000;
  const d = new Date(utcMs);
  return {
    year: d.getUTCFullYear(),
    mon: d.getUTCMonth() + 1,
    day: d.getUTCDate(),
    hour: d.getUTCHours(),
    min: d.getUTCMinutes(),
    sec: d.getUTCSeconds(),
    weekday: d.getUTCDay() === 0 ? 7 : d.getUTCDay(),
    epoch: Math.floor(Date.now() / 1000),
    tz: TZ_OFFSET_HOURS >= 0
      ? `+${String(TZ_OFFSET_HOURS).padStart(2, "0")}00`
      : `-${String(-TZ_OFFSET_HOURS).padStart(2, "0")}00`
  };
}

function pad2(n) { return String(n).padStart(2, "0"); }

function formatBeijingIso(t) {
  return `${t.year}-${pad2(t.mon)}-${pad2(t.day)} ${pad2(t.hour)}:${pad2(t.min)}:${pad2(t.sec)}`;
}

// ============================================================
// 天气: 用高德 API + 10 分钟内存缓存
// ============================================================

const weatherCodeText = (text) => {
  if (!text) return "UNKNOWN";
  if (text.indexOf("晴") >= 0) return "SUNNY";
  if (text.indexOf("多云") >= 0) return "CLOUDY";
  if (text.indexOf("阴") >= 0) return "OVERCAST";
  if (text.indexOf("雷") >= 0) return "THUNDER";
  if (text.indexOf("大雨") >= 0 || text.indexOf("暴雨") >= 0) return "HEAVY_RAIN";
  if (text.indexOf("中雨") >= 0) return "MODERATE_RAIN";
  if (text.indexOf("小雨") >= 0 || text.indexOf("阵雨") >= 0) return "LIGHT_RAIN";
  if (text.indexOf("雨") >= 0) return "RAIN";
  if (text.indexOf("雪") >= 0) return "SNOW";
  if (text.indexOf("雾") >= 0) return "FOG";
  if (text.indexOf("霾") >= 0) return "HAZE";
  return "UNKNOWN";
};

function httpGetText(host, pathAndQuery, timeoutMs) {
  return new Promise((resolve, reject) => {
    const req = https.request(
      {
        host,
        port: 443,
        method: "GET",
        path: pathAndQuery,
        timeout: timeoutMs
      },
      (res) => {
        let body = "";
        res.setEncoding("utf8");
        res.on("data", (chunk) => { body += chunk; });
        res.on("end", () => resolve({ status: res.statusCode, body }));
      }
    );
    req.on("timeout", () => req.destroy(new Error("timeout")));
    req.on("error", reject);
    req.end();
  });
}

let weatherCache = { at: 0, payload: null };

async function fetchWeather() {
  if (!AMAP_WEB_KEY) {
    return { ok: false, err: "NO_KEY" };
  }
  const now = Date.now();
  if (weatherCache.payload && now - weatherCache.at < WEATHER_CACHE_MS) {
    return { ok: true, ...weatherCache.payload, cached: true };
  }
  const path = `${AMAP_WEATHER_PATH}?city=${AMAP_CITY_ADCODE}&key=${AMAP_WEB_KEY}&extensions=all&output=json`;
  let res;
  try {
    res = await httpGetText(AMAP_WEATHER_HOST, path, WEATHER_HTTP_TIMEOUT_MS);
  } catch (e) {
    return { ok: false, err: `HTTP+${e.message}` };
  }
  if (res.status !== 200) {
    return { ok: false, err: `HTTP+CODE=${res.status}` };
  }
  let j;
  try {
    j = JSON.parse(res.body);
  } catch (e) {
    return { ok: false, err: "JSON" };
  }
  if (j.status !== "1" || !j.forecasts || !j.forecasts[0]) {
    return { ok: false, err: `NO_DATA+INFO=${j.info || ""}` };
  }
  const today = j.forecasts[0].casts && j.forecasts[0].casts[0];
  if (!today) {
    return { ok: false, err: "NO_DATA" };
  }
  const payload = {
    city: AMAP_CITY_LABEL,
    date: today.date,
    week: today.week,
    dayCode: weatherCodeText(today.dayweather),
    nightCode: weatherCodeText(today.nightweather),
    low: today.nighttemp,
    high: today.daytemp,
    updatedAt: j.forecasts[0].reporttime
  };
  weatherCache = { at: now, payload };
  return { ok: true, ...payload };
}

// ============================================================
// MQTT publish / handler 公用
// ============================================================

function pushLimited(list, item, max) {
  list.unshift(item);
  if (list.length > max) {
    list.length = max;
  }
}

function extractDeviceId(topic, payload) {
  const parts = topic.split("/");
  if (parts.length >= 3 && parts[0] === MQTT_TOPIC_PREFIX) {
    return parts[1];
  }
  return payload && payload.deviceId ? payload.deviceId : "unknown";
}

function extractSectionType(topic) {
  const parts = topic.split("/");
  if (parts.length >= 4 && parts[0] === MQTT_TOPIC_PREFIX) {
    return { deviceId: parts[1], section: parts[2], cmd: parts[3] };
  }
  return null;
}

function parsePayload(packet) {
  const text = packet.payload ? packet.payload.toString("utf8") : "";
  if (!text) {
    return { payload: {}, raw: "" };
  }

  try {
    return { payload: JSON.parse(text), raw: text };
  } catch (error) {
    return { payload: { raw: text }, raw: text, parseError: error.message };
  }
}

function updateDevice(deviceId, type, payload) {
  const current = devices.get(deviceId) || {
    deviceId,
    firstSeen: nowIso(),
    lastSeen: null,
    heartbeatCount: 0,
    attendanceCount: 0,
    testCount: 0,
    requestCount: 0
  };

  current.lastSeen = nowIso();
  current.lastType = type;
  current.rssi = payload.rssi ?? current.rssi ?? null;
  current.uptimeMs = payload.uptimeMs ?? current.uptimeMs ?? null;

  if (type === "heartbeat") {
    current.heartbeatCount += 1;
  } else if (type === "attendance") {
    current.attendanceCount += 1;
  } else if (type === "test") {
    current.testCount += 1;
  } else if (type === "request") {
    current.requestCount += 1;
  }

  devices.set(deviceId, current);
  return current;
}

function publishResponse(deviceId, cmd, payloadObj) {
  const topic = `${MQTT_TOPIC_PREFIX}/${deviceId}/response/${cmd}`;
  const body = JSON.stringify(payloadObj);
  aedes.publish(
    {
      cmd: "publish",
      topic,
      payload: Buffer.from(body, "utf8"),
      qos: 0,
      retain: false
    },
    () => {
      console.log(`[mqtt] response -> ${topic} ${body.slice(0, 160)}`);
    }
  );
}

async function handleRequestTime(deviceId, requestId, payload) {
  const t = nowBeijing();
  const response = {
    requestId,
    deviceId,
    ok: true,
    iso: formatBeijingIso(t),
    epoch: t.epoch,
    tz: t.tz,
    weekday: t.weekday
  };
  publishResponse(deviceId, "time", response);

  const req = {
    id: `${Date.now()}-${Math.random().toString(16).slice(2, 8)}`,
    receivedAt: nowIso(),
    topic: `${MQTT_TOPIC_PREFIX}/${deviceId}/request/time`,
    command: "time",
    deviceId,
    requestId,
    requestPayload: payload,
    responsePayload: response
  };
  pushLimited(requests, req, MAX_REQUESTS);
  io.emit("request", req);
}

async function handleRequestWeather(deviceId, requestId, payload) {
  const r = await fetchWeather();
  let response;
  if (r.ok) {
    response = {
      requestId,
      deviceId,
      ok: true,
      city: r.city,
      date: r.date,
      week: r.week,
      dayCode: r.dayCode,
      nightCode: r.nightCode,
      low: r.low,
      high: r.high,
      updatedAt: r.updatedAt,
      cached: !!r.cached
    };
  } else {
    response = { requestId, deviceId, ok: false, err: r.err };
  }
  publishResponse(deviceId, "weather", response);

  const req = {
    id: `${Date.now()}-${Math.random().toString(16).slice(2, 8)}`,
    receivedAt: nowIso(),
    topic: `${MQTT_TOPIC_PREFIX}/${deviceId}/request/weather`,
    command: "weather",
    deviceId,
    requestId,
    requestPayload: payload,
    responsePayload: response
  };
  pushLimited(requests, req, MAX_REQUESTS);
  io.emit("request", req);
}

function handlePublish(packet, client) {
  if (!packet || !packet.topic || packet.topic.startsWith("$SYS/")) {
    return;
  }

  const { payload, raw, parseError } = parsePayload(packet);
  const section = extractSectionType(packet.topic);

  // request/* 由服务端处理
  if (section && section.section === "request") {
    const requestId = payload.requestId || "unknown";
    if (section.cmd === "time") {
      handleRequestTime(section.deviceId, requestId, payload).catch((e) =>
        console.error("[req] time failed:", e)
      );
    } else if (section.cmd === "weather") {
      handleRequestWeather(section.deviceId, requestId, payload).catch((e) =>
        console.error("[req] weather failed:", e)
      );
    } else {
      publishResponse(section.deviceId, section.cmd, {
        requestId,
        deviceId: section.deviceId,
        ok: false,
        err: "UNKNOWN_CMD"
      });
    }
    return;
  }

  // 其它 topic 走原有分发(目前响应 topic 由服务端 publish, 这里只审计/计数)
  const topicType = packet.topic.split("/").slice(-1)[0];
  const deviceId = extractDeviceId(packet.topic, payload);
  const type = (section && section.section) || topicType || "message";
  const receivedAt = nowIso();
  const device = updateDevice(deviceId, type, payload);

  const event = {
    id: `${Date.now()}-${Math.random().toString(16).slice(2, 8)}`,
    receivedAt,
    topic: packet.topic,
    type,
    deviceId,
    clientId: client ? client.id : "broker",
    payload,
    raw,
    parseError: parseError || null
  };

  pushLimited(events, event, MAX_EVENTS);

  if (type === "attendance") {
    const record = {
      ...payload,
      receivedAt,
      topic: packet.topic,
      deviceId
    };
    pushLimited(attendance, record, MAX_ATTENDANCE);
    io.emit("attendance", record);
  }

  io.emit("event", event);
  io.emit("device", device);
}

// ============================================================
// HTTP API
// ============================================================

app.use(cors());
app.use(express.json());
app.use(express.static(path.join(__dirname, "..", "public")));

app.get("/api/status", (req, res) => {
  res.json({
    ok: true,
    startedAt: startedAt.toISOString(),
    uptimeSeconds: Math.floor(process.uptime()),
    mqtt: {
      host: MQTT_HOST,
      port: MQTT_PORT,
      clients: aedes.connectedClients
    },
    web: { port: WEB_PORT },
    counts: {
      devices: devices.size,
      events: events.length,
      attendance: attendance.length,
      requests: requests.length
    },
    time: {
      serverNowBeijing: formatBeijingIso(nowBeijing()),
      tzOffsetHours: TZ_OFFSET_HOURS
    },
    weather: {
      provider: AMAP_WEB_KEY ? "amap" : "disabled",
      cacheAgeMs: weatherCache.at ? Date.now() - weatherCache.at : null,
      cached: !!weatherCache.payload
    }
  });
});

app.get("/api/devices", (req, res) => {
  res.json(Array.from(devices.values()));
});

app.get("/api/events", (req, res) => {
  res.json(events);
});

app.get("/api/attendance", (req, res) => {
  res.json(attendance);
});

app.get("/api/requests", (req, res) => {
  res.json(requests);
});

io.on("connection", (socket) => {
  socket.emit("snapshot", {
    devices: Array.from(devices.values()),
    events,
    attendance,
    requests
  });
});

aedes.on("client", (client) => {
  console.log(`[mqtt] client connected: ${client.id}`);
});

aedes.on("clientDisconnect", (client) => {
  console.log(`[mqtt] client disconnected: ${client.id}`);
});

aedes.on("publish", handlePublish);

const mqttServer = net.createServer(aedes.handle);

mqttServer.listen(MQTT_PORT, MQTT_HOST, () => {
  console.log(`[mqtt] broker listening on ${MQTT_HOST}:${MQTT_PORT}`);
  console.log(`[req] subscribed (logical): ${MQTT_TOPIC_PREFIX}/+/request/time`);
  console.log(`[req] subscribed (logical): ${MQTT_TOPIC_PREFIX}/+/request/weather`);
});

webServer.listen(WEB_PORT, () => {
  console.log(`[web] console listening on http://0.0.0.0:${WEB_PORT}`);
});
