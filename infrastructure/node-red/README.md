# Node-RED

This directory contains the Node-RED configuration and flows for the Ma'a project.

## Objectives
- Receive sensor data through MQTT.
- Process and analyze incoming data.
- Apply intelligent irrigation rules.
- Manage leak detection alerts.
- Send commands to ESP32 devices.

## Irrigation decisions

There are three actionable irrigation decisions: above 60% soil moisture, **do not water**; below 30% with sufficient rain forecast, **do not water**; below 30% without sufficient rain forecast, **water**. The 30-60% deadband sends no irrigation alert. Invalid sensor readings are recorded as system telemetry and do not create a fourth irrigation recommendation.

Open-Meteo forecasts are refreshed every 30 minutes and cached for up to 3 hours. If the API is down, a fresh cached forecast is used. Once it expires, a dry-soil irrigation decision is suspended and a separate weather-service warning is sent; check the weather manually. Wet soil remains a no-water decision without weather data.

Irrigation and leak alerts use the same personal Telegram bot. Create it with @BotFather, start a private chat with it, then set TELEGRAM_BOT_TOKEN and TELEGRAM_CHAT_ID in the private infrastructure/.env. These two values are shared by both modules. Recreate only Node-RED after changing variables:

```powershell
docker compose -f infrastructure/docker-compose.yml up -d --no-deps --force-recreate node-red
```

Network recovery status: the ESP8266 stores MQTT soil readings in a bounded 96 KiB LittleFS queue while Wi-Fi/MQTT is unavailable and replays them after reconnect (one message every 250 ms). This was verified with a Wi-Fi interruption; keep the NodeMCU powered during the outage. Telegram alerts are working.

InfluxDB writes from irrigation and leak detection are now queued in Node-RED's `influxRetry` local filesystem context store before being sent. Failed HTTP writes retry with exponential backoff (1 second up to 5 minutes); successful 2xx responses remove the entry. Exact duplicate line-protocol entries already pending are coalesced. The bounded queue holds up to 5,000 entries per module; if it fills, the newest point is rejected and the Function node reports an error. Only the line protocol and precision are persisted; the Influx token is read from the environment when sending.

To enable the file context store, merge the `contextStorage` property from `persistent-context.fragment.js` into the existing Node-RED `/data/settings.js`, keeping all other settings and any `credentialSecret`. The active Node-RED volume has this setting and the compose service must be restarted after changing it. The flow uses an asynchronous, uncached context store so each queue update is written to disk before dispatch. Telegram's current path remains unchanged; a persistent retry queue for a Telegram API outage is optional future work.
