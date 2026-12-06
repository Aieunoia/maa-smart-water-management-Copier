# Database

InfluxDB 2 stores measurements in the `maa` organization and
`water_management` bucket. Node-RED writes MQTT measurements to it.

## Objectives

| Measurement | Module | Fields |
|---|---|---|
| `soil` | Irrigation | `soil_moisture`, `soil_raw`, `soil_state`, `soil_fault`, `alert` |
| `irrigation_decision` | Irrigation | soil fields, `irrigation_state`, `weather_available`, `rain_probability_max`, `rain_forecast_mm`, `decision_reason` |
| `irrigation_flow` | Irrigation | `flow_rate_l_min`, `flow_total_l`, optional `status` |
| `leak_flow` | Leak detection | `flow_rate_l_min`, `flow_total_l` |
| `leak_alert` | Leak detection | `alert_type`, `flow_rate_l_min`, `flow_total_l` |
| `leak_valve` | Leak detection | `valve_state`, `command_id` |

The leak measurements use `site`, `module`, and `device_id` tags and the
time Node-RED receives the MQTT message. This avoids ordering problems caused
by Wokwi's fallback clock. The locally running Node-RED uses the
`INFLUXDB_ADMIN_TOKEN` from the ignored `infrastructure/.env`; keep that file
private.
