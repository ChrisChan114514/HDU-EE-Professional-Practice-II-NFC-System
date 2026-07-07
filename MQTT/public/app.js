const socket = io();

const state = {
  devices: new Map(),
  events: [],
  attendance: [],
  status: null
};

const els = {
  socketStatus: document.getElementById("socketStatus"),
  deviceCount: document.getElementById("deviceCount"),
  eventCount: document.getElementById("eventCount"),
  attendanceCount: document.getElementById("attendanceCount"),
  clientCount: document.getElementById("clientCount"),
  devicesBody: document.getElementById("devicesBody"),
  attendanceBody: document.getElementById("attendanceBody"),
  eventsList: document.getElementById("eventsList")
};

function escapeHtml(value) {
  return String(value ?? "")
    .replaceAll("&", "&amp;")
    .replaceAll("<", "&lt;")
    .replaceAll(">", "&gt;")
    .replaceAll('"', "&quot;");
}

function fmtTime(value) {
  if (!value) {
    return "-";
  }
  const d = new Date(value);
  if (Number.isNaN(d.getTime())) {
    return value;
  }
  return d.toLocaleString();
}

async function refreshStatus() {
  const res = await fetch("/api/status");
  state.status = await res.json();
  renderMetrics();
}

function renderMetrics() {
  els.deviceCount.textContent = state.devices.size;
  els.eventCount.textContent = state.events.length;
  els.attendanceCount.textContent = state.attendance.length;
  els.clientCount.textContent = state.status?.mqtt?.clients ?? "-";
}

function renderDevices() {
  const rows = Array.from(state.devices.values())
    .sort((a, b) => String(b.lastSeen).localeCompare(String(a.lastSeen)))
    .map((d) => `
      <tr>
        <td>${escapeHtml(d.deviceId)}</td>
        <td>${escapeHtml(fmtTime(d.lastSeen))}</td>
        <td>${escapeHtml(d.lastType || "-")}</td>
        <td>${escapeHtml(d.rssi ?? "-")}</td>
        <td>${escapeHtml(d.heartbeatCount ?? 0)}</td>
        <td>${escapeHtml(d.attendanceCount ?? 0)}</td>
      </tr>
    `);

  els.devicesBody.innerHTML = rows.join("") || `<tr><td colspan="6" class="empty">No devices yet</td></tr>`;
}

function renderAttendance() {
  const rows = state.attendance.slice(0, 80).map((r) => `
    <tr>
      <td>${escapeHtml(fmtTime(r.receivedAt))}</td>
      <td>${escapeHtml(r.deviceId)}</td>
      <td>${escapeHtml(r.cardId || "-")}</td>
      <td>${escapeHtml(r.uid || "-")}</td>
      <td>${escapeHtml(r.name || "-")}</td>
      <td>${escapeHtml(r.mode || "-")}</td>
      <td>${escapeHtml(r.eventTime || "-")}</td>
    </tr>
  `);

  els.attendanceBody.innerHTML = rows.join("") || `<tr><td colspan="7" class="empty">No attendance records yet</td></tr>`;
}

function renderEvents() {
  const cards = state.events.slice(0, 80).map((event) => `
    <article class="event">
      <div class="event-head">
        <span><strong>${escapeHtml(event.type)}</strong> ${escapeHtml(event.topic)}</span>
        <span>${escapeHtml(fmtTime(event.receivedAt))}</span>
      </div>
      <pre>${escapeHtml(JSON.stringify(event.payload, null, 2))}</pre>
    </article>
  `);

  els.eventsList.innerHTML = cards.join("") || `<div class="empty">No MQTT events yet</div>`;
}

function renderAll() {
  renderMetrics();
  renderDevices();
  renderAttendance();
  renderEvents();
}

socket.on("connect", () => {
  els.socketStatus.textContent = "Live";
  els.socketStatus.className = "status-pill online";
  refreshStatus().catch(console.error);
});

socket.on("disconnect", () => {
  els.socketStatus.textContent = "Offline";
  els.socketStatus.className = "status-pill offline";
});

socket.on("snapshot", (snapshot) => {
  state.devices = new Map((snapshot.devices || []).map((d) => [d.deviceId, d]));
  state.events = snapshot.events || [];
  state.attendance = snapshot.attendance || [];
  renderAll();
});

socket.on("device", (device) => {
  state.devices.set(device.deviceId, device);
  renderAll();
});

socket.on("event", (event) => {
  state.events.unshift(event);
  state.events.length = Math.min(state.events.length, 200);
  renderAll();
});

socket.on("attendance", (record) => {
  state.attendance.unshift(record);
  state.attendance.length = Math.min(state.attendance.length, 500);
  renderAll();
});

setInterval(() => {
  refreshStatus().catch(console.error);
}, 5000);

renderAll();
