# NodeMCU bring-up

This project targets a NodeMCU v3 / ESP-12E (`nodemcuv2`) and reads a YL-38 analog soil sensor on A0.

## Safe first connection

1. Leave the external AMS1117 disconnected for the first test. The NodeMCU board already has its own 3.3 V regulator. Power the board through USB.
2. With USB unplugged, wire the YL-38 module: `VCC` to NodeMCU `3V3`, `GND` to `GND`, and `AO` to `A0`. Leave `DO` unconnected. Power the sensor from 3.3 V, not 5 V.
3. Check the board's exact A0 input limit. Most NodeMCU v3 boards include a divider for approximately 0–3.3 V at A0, but clones can differ. Keep AO at or below the verified A0 limit. The ESP8266 chip ADC itself is only 0–1.0 V.
4. Connect USB, select the board's serial port, open the PlatformIO monitor at 115200 baud, and observe the JSON readings before relying on the LED alert.

Do not connect an AMS1117 output and USB power to the NodeMCU at the same time unless the board's power path is understood. If an external regulator is later needed, identify its exact variant and pinout, check its output with a multimeter, and ensure all grounds are common.

## Calibration

`SOIL_DRY_RAW` and `SOIL_WET_RAW` are starting values only. Record raw readings from this exact sensor in the intended dry and wet conditions, then update `src/config.h`. The reported percentage is a linear normalized reading, not a laboratory soil-water percentage. This NodeMCU setup accepts a raw value of 1024 as a valid dry reading; only readings at or below `SOIL_FAULT_LOW_RAW` are marked as sensor faults.

## MQTT and dashboard path

The firmware measures every five seconds and publishes to `ma'a/site01/sensors/soil` at QoS 0. Its JSON includes `soil_moisture`, `soil_raw`, `soil_state`, `soil_fault`, and `alert`. When Wi-Fi/MQTT is disconnected, or a publish fails, messages are saved in a LittleFS JSONL queue and replayed in order after MQTT reconnects, one every 250 ms. The queue is capped at 96 KiB (roughly 35–45 minutes at the current sample rate, depending on message size); when it is full, new measurements are dropped and reported on Serial. Keep the NodeMCU powered during an outage to continue collecting samples.

LittleFS uses the NodeMCU's default 4 MB flash layout, with a 1 MB filesystem partition. The queue survives a normal reset/power cycle. With PubSubClient's QoS 0 publish API, a reset during replay can cause the last message to be repeated, and a successful local publish is not a broker acknowledgement. Downstream deduplication and acknowledged QoS 1 delivery remain follow-up reliability work. If the board loses power while Wi-Fi is unavailable before its clock has synchronized, those queued samples have no trustworthy UTC timestamp; Node-RED will timestamp them on receipt.

After changing the firmware, upload it to the NodeMCU and watch Serial at 115200 baud. Look for `LittleFS ready` at boot, `Soil measurement saved to LittleFS MQTT queue` while offline, and `One queued MQTT measurement replayed` after reconnect. Avoid formatting LittleFS during routine uploads; a filesystem erase deletes the backlog.

Copy `src/secrets.example.h` to `src/secrets.h` and fill in the Wi-Fi SSID/password, broker host, MQTT device username/password, and TLS trust setting. Keep `MQTT_USE_TLS` enabled with port `8883`. Use `MQTT_CA_CERT` for normal CA validation; for the project's local HiveMQ certificate, `MQTT_TLS_FINGERPRINT` can pin that exact certificate when the NodeMCU connects to the PC by LAN IP. `secrets.h` is ignored by Git. The MQTTX profile's host must be reachable from the NodeMCU over Wi-Fi; `localhost` and Docker's internal hostname `hivemq` are not reachable from the board. Do not paste credentials into source files other than the ignored `secrets.h`.

## Simulator note

The sibling Wokwi diagram is a legacy ESP32 example. Wokwi does not currently list ESP8266 among its supported targets, so it cannot validate this NodeMCU firmware. Use a real NodeMCU board for this project's bring-up.
