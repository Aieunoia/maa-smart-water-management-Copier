# Irrigation decision scenarios - Marrakech

Three actionable outcomes: wet soil (>60%) means do not water; dry soil (<30%) with sufficient rain forecast means do not water; dry soil (<30%) without sufficient forecast rain means water. The 30-60% band is neutral.

Simulated forecast rule: max probability >=50% OR cumulative rain >=0.5 mm during the next 6 hours. The API fallback uses cached weather for up to 3 hours; after expiry the dry-soil recommendation is suspended and a separate availability warning asks for a manual weather check.

The scenarios ran active Node-RED functions in an isolated simulation. Generated soil, decision, and weather points tagged esp8266-irrigation-report-N were accepted by InfluxDB (HTTP 204). Three Telegram alerts were accepted by the personal bot and marked SIMULATION. These are simulated readings; the physical sensor-to-MQTT path still needs a live check.

| # | Scenario | Simulated time | Moisture / ADC | Forecast | Irrigation state | InfluxDB | Telegram |
|---:|---|---|---|---|---|---|---|
| 1 | Wet soil: do not water | T+0 h 00 | 80% / 417 | Unavailable | NE_PAS_ARROSER_SOL_HUMIDE | 204 (soil + decision) | Acceptée (ID 6) |
| 2 | Dry soil and sufficient rain forecast: do not water | T+0 h 00 | 20% / 872 | 80% / 2.6 mm | NE_PAS_ARROSER_PLUIE | 204 (soil + decision + weather) | Acceptée (ID 7) |
| 3 | Dry soil and no sufficient rain forecast: water | T+0 h 00 | 20% / 872 | 10% / 0 mm | ARROSER | 204 (soil + decision + weather) | Acceptée (ID 8) |
| 4 | Weather API down and cached forecast expired: suspend decision | T+3 h 01 | 20% / 872 | Unavailable | No irrigation decision | 204 (soil + decision) | Not sent |
