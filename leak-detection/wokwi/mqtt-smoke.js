// Check the local HiveMQ TLS listener and the leak device's MQTT permissions.
// Reads ignored include/config.h; never prints credentials or certificate data.
const fs = require("node:fs");
const path = require("node:path");
const tls = require("node:tls");

const config = fs.readFileSync(path.join(__dirname, "include", "config.h"), "utf8");
function setting(name) {
  if (name === "MQTT_PORT") {
    const port = config.match(/^#define\s+MQTT_PORT\s+(\d+)/m);
    if (!port) throw new Error("Missing MQTT_PORT in include/config.h");
    return Number(port[1]);
  }
  const match = config.match(new RegExp(`^#define\\s+${name}\\s+("(?:[^"\\\\]|\\\\.)*")`, "m"));
  if (!match) throw new Error(`Missing ${name} in include/config.h`);
  return JSON.parse(match[1]);
}

const ca = config.match(/-----BEGIN CERTIFICATE-----[\s\S]*?-----END CERTIFICATE-----/);
if (!ca) throw new Error("Missing broker CA certificate in include/config.h");
const topics = [
  "ma'a/site01/leak/flow",
  "ma'a/site01/leak/alert",
  "ma'a/site01/leak/valve/status",
];
const commandTopic = "ma'a/site01/leak/valve/command";
const str = (value) => {
  const bytes = Buffer.from(value, "utf8");
  const length = Buffer.alloc(2);
  length.writeUInt16BE(bytes.length);
  return Buffer.concat([length, bytes]);
};
const id = (value) => {
  const bytes = Buffer.alloc(2);
  bytes.writeUInt16BE(value);
  return bytes;
};
function frame(type, payload) {
  let remaining = payload.length;
  const length = [];
  do {
    let digit = remaining % 128;
    remaining = Math.floor(remaining / 128);
    if (remaining) digit |= 0x80;
    length.push(digit);
  } while (remaining);
  return Buffer.concat([Buffer.from([type, ...length]), payload]);
}

const connect = frame(0x10, Buffer.concat([
  str("MQTT"),
  Buffer.from([4, 0xc2, 0, 30]),
  str(`leak-smoke-${process.pid}`),
  str(setting("MQTT_USERNAME")),
  str(setting("MQTT_PASSWORD")),
]));
const subscribe = frame(0x82, Buffer.concat([id(1), str(commandTopic), Buffer.from([1])]));
const payloads = [
  { flow_rate_l_min: 0, flow_total_l: 0 },
  { alert_type: "SMOKE_TEST", flow_rate_l_min: 0 },
  { valve_state: "OPEN", command_id: "" },
];
const publish = (index) => frame(0x32, Buffer.concat([
  str(topics[index]),
  id(index + 2),
  Buffer.from(JSON.stringify({
    device_id: "leak-smoke-probe",
    module: "leak_detection",
    timestamp: new Date().toISOString(),
    data: payloads[index],
  })),
]));

const socket = tls.connect({
  host: process.env.MQTT_CONNECT_HOST || "127.0.0.1",
  port: Number(setting("MQTT_PORT")),
  servername: setting("MQTT_HOST"),
  ca: ca[0],
  minVersion: "TLSv1.2",
  maxVersion: "TLSv1.2",
  rejectUnauthorized: true,
});
let buffer = Buffer.alloc(0);
let stage = "connect";
let complete = false;
let failed = false;
const timer = setTimeout(() => fail(new Error(`Timed out during ${stage}`)), 10000);
function fail(error) {
  if (failed || complete) return;
  failed = true;
  clearTimeout(timer);
  console.error(`MQTT smoke test failed: ${error.message}`);
  process.exitCode = 1;
  socket.destroy();
}
socket.on("error", fail);
socket.on("close", () => {
  if (!complete && !failed) fail(new Error(`Connection closed during ${stage}`));
});
socket.on("secureConnect", () => {
  console.log("TLS certificate verified");
  socket.write(connect);
});
socket.on("data", (chunk) => {
  buffer = Buffer.concat([buffer, chunk]);
  while (buffer.length >= 2) {
    let remaining = 0;
    let multiplier = 1;
    let position = 1;
    let digit;
    do {
      if (position >= buffer.length) return;
      digit = buffer[position++];
      remaining += (digit & 0x7f) * multiplier;
      multiplier *= 128;
    } while (digit & 0x80);
    if (buffer.length < position + remaining) return;
    const type = buffer[0] >> 4;
    const body = buffer.subarray(position, position + remaining);
    buffer = buffer.subarray(position + remaining);
    if (stage === "connect" && type === 2) {
      if (body[1] !== 0) return fail(new Error(`CONNACK code ${body[1]}`));
      console.log("MQTT login accepted");
      stage = "subscribe";
      socket.write(subscribe);
    } else if (stage === "subscribe" && type === 9) {
      if (body[2] === 0x80) return fail(new Error("Command subscription denied"));
      console.log("Command subscription accepted");
      stage = "publish-0";
      socket.write(publish(0));
    } else if (stage.startsWith("publish-") && type === 4) {
      const index = Number(stage.slice(8));
      if (body.readUInt16BE(0) !== index + 2) return fail(new Error("Unexpected PUBACK"));
      console.log(`Publish accepted: ${topics[index]}`);
      if (index === topics.length - 1) {
        complete = true;
        clearTimeout(timer);
        socket.end(frame(0xe0, Buffer.alloc(0)));
      } else {
        stage = `publish-${index + 1}`;
        socket.write(publish(index + 1));
      }
    }
  }
});
