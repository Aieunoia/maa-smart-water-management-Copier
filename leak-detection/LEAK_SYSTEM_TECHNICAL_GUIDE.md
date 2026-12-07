# Ma'a leak detection: technical guide

This document describes the **current leak simulation on this PC** and how its readings reach the web dashboard. The Wokwi ESP32 is a simulation: the knob represents water flow and the LEDs represent outputs; there is no physical flow meter or valve connected yet.

## 1. The whole route

```text
Wokwi ESP32
  | MQTT over TLS: flow, alert, valve status
  v
HiveMQ broker (Docker)
  | subscriptions
  v
Node-RED (Docker) ----------------------> Telegram Bot API
  | format and write Influx line protocol    | alert + CLOSE button
  v                                            | CLOSE command through Node-RED/MQTT
InfluxDB 2 (Docker) <--------------------------+ valve status from ESP32
  | Flux queries
  v
Grafana (Docker) -> Ma'a Water Overview in the browser
```

The broker transports messages; it is **not** the history database. Node-RED subscribes to the MQTT topics, sends Telegram notifications and valve commands, and writes measurements to InfluxDB. Grafana reads InfluxDB; it does not subscribe to MQTT directly. MQTTX can subscribe to permitted topics for inspection, but it is not required for the pipeline. A `Not authorized (135)` result in MQTTX means that account's broker ACL does not permit that subscription.

## 2. Services and where to open them

The stack is defined in [`infrastructure/docker-compose.yml`](../infrastructure/docker-compose.yml).

| Component | Container | Local address | Role |
|---|---|---|---|
| HiveMQ | `hivemq` | MQTT `1883`, TLS MQTT `8883`, control center `http://localhost:8080` | MQTT broker and access control |
| Node-RED | `maa-node-red` | `http://localhost:1880` | MQTT processing, Telegram, database writes |
| InfluxDB 2 | `maa-influxdb` | `http://localhost:8086` | Time series database and Data Explorer |
| Grafana | `maa-grafana` | `http://localhost:3000` | Web dashboard |

From the `infrastructure` folder, start the configured stack with `docker compose up -d`. Its `.env` file must already contain this PC's private values. The `node_red_data`, `influxdb_data`, and `grafana_data` Docker volumes preserve application state across container restarts. Grafana's data source and dashboard are also provisioned from the files under `infrastructure/grafana/`.

## 3. Wokwi firmware and leak rules

Open `leak-detection/wokwi` in VS Code, run `./build.cmd` in PowerShell, and choose **Wokwi: Start Simulator**. The firmware is [`src/main.cpp`](wokwi/src/main.cpp). Its MQTT settings are in the private, Git-ignored `wokwi/include/config.h`, made from [`config.example.h`](wokwi/include/config.example.h).

The flow knob simulates `0` to `20 L/min`. The TAP switch starts or resets a demo episode. The DAY/NIGHT switch selects the rule being demonstrated. **Five real seconds represent one simulated minute**; the displayed total litres use that accelerated clock. The total is a cumulative value for the current simulator run, and can reset when the simulator restarts. It is not a building lifetime total.

| Condition | Firmware behavior |
|---|---|
| Night, positive flow for 7 simulated minutes (about 35 real seconds) | Publish `NIGHT_FLOW` alert. If flow exceeds 15 L/min, close the valve automatically. |
| Day, flow above 15 L/min for 15 simulated minutes (about 75 real seconds) | Publish `DAY_HIGH_FLOW` alert. Valve can then be closed by the simulated app button or a valid MQTT command. |
| Valve closed or tap closed | Published flow becomes `0 L/min`. |

The simulated valve starts **OPEN** so a test can produce flow. The local close button is intentionally gated by an active daytime alert. Closing the TAP resets the episode and reopens the simulated valve. The serial monitor shows local state; MQTT messages are published only when Wi-Fi, UTC time, and the configured broker connection are working.

## 4. MQTT topics and message shapes

The leak device identifies itself as `esp32-leak-01`, with `module: "leak_detection"`. These are the live topics:

| Topic | Publisher | Subscriber | Meaning |
|---|---|---|---|
| `ma'a/site01/leak/flow` | ESP32 | Node-RED | Flow rate and cumulative litres, normally about every 5 seconds of simulator time |
| `ma'a/site01/leak/alert` | ESP32 | Node-RED | Rule event: `NIGHT_FLOW` or `DAY_HIGH_FLOW` |
| `ma'a/site01/leak/valve/status` | ESP32 | Node-RED | Reported `OPEN` or `CLOSED` state and command ID |
| `ma'a/site01/leak/valve/command` | Node-RED | ESP32 | `CLOSE` command from an authorized Telegram button |

Example flow message:

```json
{
  "device_id": "esp32-leak-01",
  "module": "leak_detection",
  "timestamp": "2026-12-05T15:37:10Z",
  "data": {"flow_rate_l_min": 15.99, "flow_total_l": 73.8}
}
```

The alert has `data.alert_type`, `data.flow_rate_l_min`, and `data.flow_total_l`. Valve status has `data.valve_state` and `data.command_id`. The `timestamp` inside the MQTT payload comes from the simulator. Wokwi's fallback clock caused some older records to appear out of order. **The current Node-RED database writers use the time they receive the message**, making new Grafana records sort in the order received. The old records remain in InfluxDB; recent dashboard lists avoid mixing them into the live demonstration.

MQTT uses TLS on port `8883` for the leak integration. The ESP32 validates the broker CA certificate; Node-RED uses its mounted CA certificate at `/data/hivemq-ca.pem`. MQTT user permissions are controlled by HiveMQ. A client can see only topics its account is permitted to subscribe to.

## 5. What Node-RED does

The shareable leak flow is [`leak-detection/node-red/flows.json`](node-red/flows.json), and the live editor is at `http://localhost:1880`. The active flow subscribes to all three ESP32 leak topics. Its debug nodes labelled **Débit reçu** and **État reçu** show incoming MQTT messages. Receiving a message there proves MQTT delivery, but not yet a database write.

Three formatting functions create InfluxDB line protocol points for flow, alert, and valve status. An HTTP Request node posts them to InfluxDB's `/api/v2/write` endpoint. **Influx write HTTP status = `204`** confirms InfluxDB accepted the point. The status debug node shows the status code without displaying the database token.

For alerts, Node-RED prepares a readable French Telegram notification. The bot's **Fermer la vanne** button is checked against the authorized chat ID and a 10-minute age limit. Node-RED publishes a `CLOSE` command with a unique `command_id`; the ESP32 reports its actual state on `.../valve/status`. The immediate command response means the command was sent; the separate `CLOSED` status is the confirmation that the ESP32 closed its simulated valve. Telegram notifications and the button are separate from Grafana's database history.

After editing Node-RED nodes in the web editor, click **Deploy**. A changed flow that is not deployed may show MQTT input debug messages while its new database connections are still inactive. The versioned `flows.json` should be kept in sync with the deployed flow for future imports.

## 6. How InfluxDB stores the data

InfluxDB uses organization `maa` and bucket `water_management`. A measurement is like a named group of time series, **not** a SQL table. The leak integration uses:

| Measurement | Fields | Meaning |
|---|---|---|
| `leak_flow` | `flow_rate_l_min`, `flow_total_l` | Repeated readings and cumulative run volume |
| `leak_alert` | `alert_type`, `flow_rate_l_min`, `flow_total_l` | Alert event and its readings |
| `leak_valve` | `valve_state`, `command_id` | Each valve status report |

The points also carry `site=site01`, `module=leak_detection`, and `device_id=esp32-leak-01` tags. Node-RED writes the arrival time as the database timestamp. The Telegram message text and chat ID are **not** stored as leak measurements. The same bucket also contains irrigation data, such as `soil` and `irrigation_flow` when that model publishes and its flow writes are active.

To inspect raw records, open InfluxDB **Data Explorer**, select bucket `water_management`, and filter by one of the measurements above. Seeing `leak_flow`, `leak_alert`, and `leak_valve` there proves the database side is working.

## 7. Grafana dashboard and why values can differ

Open `http://localhost:3000`, then **Dashboards → Maa Water → Ma'a Water Overview**. The provisioned datasource is **Maa InfluxDB** using Flux. Its URL inside Docker is `http://influxdb:8086`; `localhost:8086` is the address used by a browser on this PC. The dashboard definition is [`maa-water-overview.json`](../infrastructure/grafana/dashboards/maa-water-overview.json).

The current layout has colored cards for **Current valve state**, **Current flow**, and **Water used**. Under them are compact tables for **Flow changes**, **Leak alerts**, and **Latest valve reports**. Soil moisture and irrigation flow panels appear lower on the same shared overview. The page refreshes every 10 seconds and opens on the last 10 minutes.

The **Current flow** card selects the newest `leak_flow.flow_rate_l_min` point in the last 24 hours. It can show `0` after closure even while **Flow changes** still lists an earlier `15.99 L/min`: that table is history. The **Water used** card selects the newest `flow_total_l` reading; it is the simulator's run total and may reset on a new run. The **Current valve state** card selects the newest `leak_valve.valve_state` report. **Latest valve reports** lists the six newest status reports, including repeated CLOSED reports, with their times. Alert and flow change lists show recent events from the last hour. The time picker can be extended to view longer periods in the other panels.

If a card looks stale, first check whether Wokwi published a new message, whether Node-RED's **Influx write HTTP status** is `204`, and whether a newer point appears in InfluxDB. Refresh Grafana after a dashboard layout change. Existing cards show the last stored values; they are not proof that the simulator is currently connected.

## 8. Credentials and private files

The repository contains **names and examples**, not the working secret values. Never paste bot tokens, MQTT passwords, Influx tokens, or private keys into this guide, screenshots, commits, or chat.

| Where | Values | Used by |
|---|---|---|
| `infrastructure/.env` (private, ignored by Git) | HiveMQ control center and keystore values; `TELEGRAM_BOT_TOKEN`, `TELEGRAM_CHAT_ID`; `INFLUXDB_USERNAME`, `INFLUXDB_PASSWORD`, `INFLUXDB_ADMIN_TOKEN`, `INFLUXDB_ORG`, `INFLUXDB_BUCKET`; `GRAFANA_ADMIN_USER`, `GRAFANA_ADMIN_PASSWORD` | Docker Compose injects values into services |
| `leak-detection/wokwi/include/config.h` (private, ignored by Git) | Wokwi Wi-Fi SSID/password, MQTT host/port, MQTT username/password, public CA certificate | ESP32 build and secure MQTT connection |
| Node-RED's persistent `/data` volume | MQTT broker connection credentials and node configuration | Node-RED broker client |
| `infrastructure/certs/` and HiveMQ security files | Broker TLS trust/configuration; protect any private key material | HiveMQ and Node-RED TLS |

Start from [`infrastructure/.env.example`](../infrastructure/.env.example) and the Wokwi `config.example.h` when configuring another PC. A public CA certificate is not a password, but the MQTT client must still verify the correct broker certificate and hostname. Grafana's provisioned datasource receives `INFLUXDB_ADMIN_TOKEN` through its Docker environment and stores it as a secure datasource setting. Node-RED gets the same variable through Compose and uses it for InfluxDB HTTP writes. The Telegram bot token permits control of the bot; if it was ever exposed, rotate it in BotFather and update the private `.env` file.

## 9. Quick end-to-end check

1. Start the Docker stack and confirm HiveMQ, Node-RED, InfluxDB, and Grafana open at the addresses above.
2. Build and start Wokwi. Wait for the serial monitor's MQTT connection message.
3. Open TAP and turn FLOW above zero. Check **Débit reçu** in Node-RED, then **Influx write HTTP status: 204**.
4. Check `leak_flow` in InfluxDB Data Explorer and **Current flow** in Grafana. Grafana can take up to its 10-second refresh interval to update.
5. Trigger a night or day alert. Check Telegram, `leak_alert`, and the Grafana **Leak alerts** list.
6. Close the valve using the relevant rule or authorized command. Check the ESP32 serial state, `leak_valve` in InfluxDB, Grafana's valve card and latest reports, and the next flow reading of `0 L/min`.

If MQTT input appears but no Influx point appears, inspect the **Influx write HTTP status** node. If it does not appear, make sure the Node-RED flow is deployed and its input is wired to the save function. If Influx has the point but Grafana does not, refresh Grafana and check the panel's time range and measurement name.
