# NodeMCU bring-up

This project targets a NodeMCU v3 / ESP-12E (`nodemcuv2`) and reads a YL-38 analog soil sensor on A0.

## Safe first connection

1. Leave the external AMS1117 disconnected for the first test. The NodeMCU board already has its own 3.3 V regulator. Power the board through USB.
2. With USB unplugged, wire the YL-38 module: `VCC` to NodeMCU `3V3`, `GND` to `GND`, and `AO` to `A0`. Leave `DO` unconnected. Power the sensor from 3.3 V, not 5 V.
3. Check the board's exact A0 input limit. Most NodeMCU v3 boards include a divider for approximately 0–3.3 V at A0, but clones can differ. Keep AO at or below the verified A0 limit. The ESP8266 chip ADC itself is only 0–1.0 V.
4. Connect USB, select the board's serial port, open the PlatformIO monitor at 115200 baud, and observe the JSON readings before relying on the LED alert.

Do not connect an AMS1117 output and USB power to the NodeMCU at the same time unless the board's power path is understood. If an external regulator is later needed, identify its exact variant and pinout, check its output with a multimeter, and ensure all grounds are common.

## Calibration

`SOIL_DRY_RAW` and `SOIL_WET_RAW` are starting values only. Record raw readings from this exact sensor in the intended dry and wet conditions, then update `src/config.h`. The reported percentage is a linear normalized reading, not a laboratory soil-water percentage. The fault flag currently reports readings very close to ADC ground or full scale; adjust its limits if the calibrated sensor legitimately reaches either end.

## MQTT and dashboard path

The firmware publishes every five seconds to `ma'a/site01/sensors/soil` at QoS 0. Its JSON includes `soil_moisture`, `soil_raw`, `soil_state`, `soil_fault`, and `alert`. This matches the existing HiveMQ permission and Node-RED irrigation flow; Node-RED writes the fields to the `maa/water_management` InfluxDB bucket, and Grafana reads that bucket.

Copy `src/secrets.example.h` to `src/secrets.h` and fill in the Wi-Fi SSID/password, broker host, MQTT device username/password, and TLS trust setting. Keep `MQTT_USE_TLS` enabled with port `8883`. Use `MQTT_CA_CERT` for normal CA validation; for the project's local HiveMQ certificate, `MQTT_TLS_FINGERPRINT` can pin that exact certificate when the NodeMCU connects to the PC by LAN IP. `secrets.h` is ignored by Git. The MQTTX profile's host must be reachable from the NodeMCU over Wi-Fi; `localhost` and Docker's internal hostname `hivemq` are not reachable from the board. Do not paste credentials into source files other than the ignored `secrets.h`.

## Simulator note

The sibling Wokwi diagram is a legacy ESP32 example. Wokwi does not currently list ESP8266 among its supported targets, so it cannot validate this NodeMCU firmware. Use a real NodeMCU board for this project's bring-up.
