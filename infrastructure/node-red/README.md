# Node-RED

This directory contains the Node-RED configuration and flows for the Ma'a project.

## Objectives
- Receive sensor data through MQTT.
- Process and analyze incoming data.
- Apply intelligent irrigation rules.
- Manage leak detection alerts.
- Send commands to ESP32 devices.

## Irrigation decisions

The irrigation flow polls Open-Meteo every 30 minutes for Marrakech (31.6258, -7.9892), caches hourly precipitation probability and amount, and checks the next 6 hours. Rain is considered announced when the maximum probability is at least 50% or forecast precipitation totals at least 0.5 mm.

Each new soil sample triggers a decision using the cached forecast. Node-RED publishes the decision on `ma'a/site01/irrigation/decision` with QoS 1 and retain disabled, as required by the broker permission on this topic. It stores the history in `water_management` under `irrigation_decision`. Telegram sends a message when the state changes. `ARROSER`, `METEO_INDISPONIBLE`, and `CAPTEUR_HORS_PLAGE` also repeat every 3 hours while they persist. Intermediate soil moisture (30–60%) sends no Telegram message.
