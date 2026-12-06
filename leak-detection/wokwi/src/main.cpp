#include <Arduino.h>
#include <ArduinoJson.h>
#include <PubSubClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <sys/time.h>
#include <time.h>

#if __has_include("config.h")
#include "config.h"
#else
#include "config.example.h"
#endif

#if __has_include("build_epoch.h")
#include "build_epoch.h"
#endif

constexpr char DEVICE_ID[] = "esp32-leak-01";
constexpr char MODULE_ID[] = "leak_detection";
constexpr char FLOW_TOPIC[] = "ma'a/site01/leak/flow";
constexpr char ALERT_TOPIC[] = "ma'a/site01/leak/alert";
constexpr char VALVE_COMMAND_TOPIC[] = "ma'a/site01/leak/valve/command";
constexpr char VALVE_STATUS_TOPIC[] = "ma'a/site01/leak/valve/status";
constexpr unsigned long FLOW_PUBLISH_MS = 5000;
constexpr unsigned long RECONNECT_MS = 10000;

WiFiClientSecure tlsClient;
PubSubClient mqttClient(tlsClient);
unsigned long lastWiFiAttemptMs = 0;
unsigned long lastMqttAttemptMs = 0;
unsigned long lastFlowPublishMs = 0;
unsigned long lastClockLogMs = 0;
bool clockRequested = false;
bool usedBuildClock = false;
bool statusPending = true;
bool alertPending = false;
const char *alertKind = "";
char lastCommandId[48] = "";

bool mqttConfigured() {
  return MQTT_HOST[0] != '\0' && MQTT_USERNAME[0] != '\0' &&
         MQTT_PASSWORD[0] != '\0' && MQTT_CA_CERT[0] != '\0';
}

bool utcTimestamp(char *output, size_t outputSize) {
  const time_t now = time(nullptr);
  if (now < 1577836800) {  // Wait for NTP: 2020-01-01 UTC.
    return false;
  }
  struct tm utc;
  gmtime_r(&now, &utc);
  return strftime(output, outputSize, "%Y-%m-%dT%H:%M:%SZ", &utc) != 0;
}

bool validCommandId(const char *id) {
  if (!id || !id[0]) return false;
  size_t length = 0;
  for (; id[length] != '\0'; ++length) {
    const char ch = id[length];
    if (length >= sizeof(lastCommandId) - 1 ||
        !((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
          (ch >= '0' && ch <= '9') || ch == '-' || ch == '_')) {
      return false;
    }
  }
  return length > 0;
}

void onMqttMessage(char *topic, byte *payload, unsigned int length);
void maintainNetwork(unsigned long nowMs);
void publishValveStatus();
void publishFlow(float flowRate);
void publishAlert(float flowRate);

// Wokwi demonstration inputs. The knob represents a flow sensor; the switches
// stand in for a tap and for the 02:30-05:30 time window until we have a clock.
constexpr int FLOW_PIN = 34;
constexpr int TAP_PIN = 27;
constexpr int NIGHT_PIN = 26;
constexpr int APP_CLOSE_PIN = 25;

// Visible outputs. The blue LED represents a valve actuator for now.
constexpr int FLOW_LED_PIN = 18;
constexpr int ALERT_LED_PIN = 19;
constexpr int VALVE_LED_PIN = 21;

constexpr float MAX_FLOW_L_MIN = 20.0f;
constexpr float HIGH_FLOW_L_MIN = 15.0f;
constexpr unsigned long NIGHT_LIMIT_MIN = 7;
constexpr unsigned long DAY_LIMIT_MIN = 15;
constexpr unsigned long SAMPLE_MS = 250;
constexpr unsigned long PRINT_MS = 1000;

// Demo speed: five real seconds represent one minute of open-tap time.
// Use 60000 for real time when replacing the switches with actual inputs.
constexpr unsigned long DEMO_MS_PER_MINUTE = 5000;

bool wasTapOpen = false;
bool valveClosed = false;
bool alertActive = false;
bool wasAppButtonPressed = false;
unsigned long tapOpenedAtMs = 0;
unsigned long lastSampleMs = 0;
unsigned long lastPrintMs = 0;
float totalLiters = 0.0f;

void setup() {
  Serial.begin(115200);
  pinMode(FLOW_PIN, INPUT);
  pinMode(TAP_PIN, INPUT);
  pinMode(NIGHT_PIN, INPUT);
  pinMode(APP_CLOSE_PIN, INPUT_PULLUP);
  pinMode(FLOW_LED_PIN, OUTPUT);
  pinMode(ALERT_LED_PIN, OUTPUT);
  pinMode(VALVE_LED_PIN, OUTPUT);
  Serial.println("Leak demo: set DAY/NIGHT, open TAP, then turn FLOW knob.");
  Serial.println("Demo clock: 5 real seconds = 1 minute for the leak rules.");
  if (mqttConfigured()) {
    tlsClient.setCACert(MQTT_CA_CERT);
    mqttClient.setServer(MQTT_HOST, MQTT_PORT);
    mqttClient.setCallback(onMqttMessage);
    mqttClient.setBufferSize(512);
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    lastWiFiAttemptMs = millis();
    Serial.println("MQTT config found; connecting to Wi-Fi.");
  } else {
    Serial.println("MQTT config incomplete; offline simulation continues.");
  }
}

void loop() {
  const unsigned long nowMs = millis();
  maintainNetwork(nowMs);
  const unsigned long elapsedMs = nowMs - lastSampleMs;
  if (elapsedMs < SAMPLE_MS) {
    delay(1);
    return;
  }
  lastSampleMs = nowMs;

  const bool tapOpen = digitalRead(TAP_PIN) == HIGH;
  const bool night = digitalRead(NIGHT_PIN) == HIGH;
  const bool appButtonPressed = digitalRead(APP_CLOSE_PIN) == LOW;

  if (tapOpen && !wasTapOpen) {
    tapOpenedAtMs = nowMs;
    Serial.println("TAP OPEN: timer started.");
  } else if (!tapOpen && wasTapOpen) {
    valveClosed = false;
    alertActive = false;
    alertPending = false;
    alertKind = "";
    lastCommandId[0] = '\0';
    statusPending = true;
    Serial.println("TAP CLOSED: timer and alarm reset; valve reopened.");
  }
  wasTapOpen = tapOpen;

  const float knobFlow = analogRead(FLOW_PIN) * MAX_FLOW_L_MIN / 4095.0f;
  const float flowRate = (tapOpen && !valveClosed) ? knobFlow : 0.0f;
  const unsigned long openDemoMinutes = tapOpen
      ? (nowMs - tapOpenedAtMs) / DEMO_MS_PER_MINUTE
      : 0;

  // Interpretation of the handwritten draft: night alert after 7 minutes of
  // flow, then automatic closure if flow is above 15 L/min. During the day,
  // alert after 15 minutes above 15 L/min and allow an app-requested closure.
  if (tapOpen && flowRate > 0.0f) {
    if (night && openDemoMinutes >= NIGHT_LIMIT_MIN) {
      if (!alertActive) {
        alertActive = true;
        alertKind = "NIGHT_FLOW";
        alertPending = true;
        Serial.println("ALERT: tap still flowing at night (Telegram later).");
      }
      if (flowRate > HIGH_FLOW_L_MIN && !valveClosed) {
        valveClosed = true;
        statusPending = true;
        Serial.println("VALVE CLOSED AUTOMATICALLY: night flow above 15 L/min.");
      }
    } else if (!night && openDemoMinutes >= DAY_LIMIT_MIN &&
               flowRate > HIGH_FLOW_L_MIN && !alertActive) {
      alertActive = true;
      alertKind = "DAY_HIGH_FLOW";
      alertPending = true;
      Serial.println("ALERT: long high flow during day (Telegram later).");
    }
  }

  if (appButtonPressed && !wasAppButtonPressed && tapOpen && !night &&
      alertActive && !valveClosed) {
    valveClosed = true;
    statusPending = true;
    Serial.println("VALVE CLOSED: simulated app command.");
  }
  wasAppButtonPressed = appButtonPressed;

  // The measured volume follows the accelerated demo clock too.
  if (!valveClosed) {
    totalLiters += flowRate * elapsedMs / DEMO_MS_PER_MINUTE;
  }

  digitalWrite(FLOW_LED_PIN, tapOpen && !valveClosed && flowRate > 0.0f);
  digitalWrite(ALERT_LED_PIN, alertActive);
  digitalWrite(VALVE_LED_PIN, valveClosed);

  if (mqttClient.connected()) {
    if (alertPending) publishAlert(flowRate);
    if (statusPending) publishValveStatus();
    if (nowMs - lastFlowPublishMs >= FLOW_PUBLISH_MS) {
      lastFlowPublishMs = nowMs;
      publishFlow(valveClosed ? 0.0f : flowRate);
    }
  }

  if (nowMs - lastPrintMs >= PRINT_MS) {
    lastPrintMs = nowMs;
    Serial.print(night ? "NIGHT" : "DAY");
    Serial.print(" | tap: ");
    Serial.print(tapOpen ? "OPEN" : "CLOSED");
    Serial.print(" | demo min: ");
    Serial.print(openDemoMinutes);
    Serial.print(" | flow: ");
    Serial.print(valveClosed ? 0.0f : flowRate, 2);
    Serial.print(" L/min | total: ");
    Serial.print(totalLiters, 2);
    Serial.print(" L | alert: ");
    Serial.print(alertActive ? "YES" : "NO");
    Serial.print(" | valve: ");
    Serial.println(valveClosed ? "CLOSED" : "OPEN");
  }
}

void onMqttMessage(char *topic, byte *payload, unsigned int length) {
  if (strcmp(topic, VALVE_COMMAND_TOPIC) != 0) return;

  JsonDocument command;
  if (deserializeJson(command, payload, length)) {
    Serial.println("MQTT command ignored: invalid JSON.");
    return;
  }

  const char *deviceId = command["device_id"];
  const char *module = command["module"];
  const char *action = command["data"]["action"];
  const char *commandId = command["data"]["command_id"];
  if (!deviceId || strcmp(deviceId, DEVICE_ID) != 0 || !module ||
      strcmp(module, MODULE_ID) != 0 || !action ||
      strcmp(action, "CLOSE") != 0 || !validCommandId(commandId)) {
    Serial.println("MQTT command ignored: wrong target, action or command ID.");
    return;
  }

  if (strcmp(lastCommandId, commandId) == 0) {
    Serial.println("MQTT command repeated; reporting current valve state.");
  } else {
    snprintf(lastCommandId, sizeof(lastCommandId), "%s", commandId);
    valveClosed = true;
    Serial.println("VALVE CLOSED: MQTT command received.");
  }
  statusPending = true;
}

void maintainNetwork(unsigned long nowMs) {
  if (!mqttConfigured()) return;

  if (WiFi.status() != WL_CONNECTED) {
    clockRequested = false;
    if (nowMs - lastWiFiAttemptMs >= RECONNECT_MS) {
      lastWiFiAttemptMs = nowMs;
      WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
      Serial.println("Wi-Fi reconnecting...");
    }
    return;
  }

  if (!clockRequested) {
    configTime(0, 0, "pool.ntp.org", "time.nist.gov");
    clockRequested = true;
    Serial.println("Wi-Fi connected; requesting UTC time.");
  }

  if (!mqttClient.connected()) {
    char timestamp[21];
    // Wokwi demo fallback: keep certificate validation enabled if virtual NTP
    // is unavailable. build.cmd writes the host's UTC epoch before compiling.
#ifdef WOKWI_BUILD_EPOCH
    if (!usedBuildClock && nowMs >= 15000 &&
        !utcTimestamp(timestamp, sizeof(timestamp))) {
      timeval buildTime = {
          static_cast<time_t>(WOKWI_BUILD_EPOCH + nowMs / 1000), 0};
      settimeofday(&buildTime, nullptr);
      usedBuildClock = true;
      Serial.println("UTC set from build time for Wokwi demo.");
    }
#endif
    if (!utcTimestamp(timestamp, sizeof(timestamp))) {
      if (nowMs - lastClockLogMs >= RECONNECT_MS) {
        lastClockLogMs = nowMs;
        Serial.print("Waiting for UTC time before MQTT; epoch=");
        Serial.println(static_cast<long>(time(nullptr)));
      }
      return;
    }
    if (lastMqttAttemptMs != 0 &&
        nowMs - lastMqttAttemptMs < RECONNECT_MS) return;
    lastMqttAttemptMs = nowMs;
    if (mqttClient.connect(DEVICE_ID, MQTT_USERNAME, MQTT_PASSWORD)) {
      if (mqttClient.subscribe(VALVE_COMMAND_TOPIC, 1)) {
        Serial.println("MQTT connected; subscribed to valve commands.");
      } else {
        Serial.println("MQTT connected, but valve subscription failed.");
      }
      statusPending = true;
    } else {
      Serial.print("MQTT connection failed, state=");
      Serial.println(mqttClient.state());
      char tlsError[128] = {};
      const int tlsCode = tlsClient.lastError(tlsError, sizeof(tlsError));
      if (tlsCode != 0) {
        Serial.print("TLS error: ");
        Serial.println(tlsError);
      }
    }
    return;
  }

  mqttClient.loop();
}

void publishValveStatus() {
  char timestamp[21];
  if (!utcTimestamp(timestamp, sizeof(timestamp))) return;
  char message[256];
  const int length = snprintf(
      message, sizeof(message),
      "{\"device_id\":\"%s\",\"module\":\"%s\",\"timestamp\":\"%s\","
      "\"data\":{\"valve_state\":\"%s\",\"command_id\":\"%s\"}}",
      DEVICE_ID, MODULE_ID, timestamp, valveClosed ? "CLOSED" : "OPEN",
      lastCommandId);
  if (length <= 0 || length >= static_cast<int>(sizeof(message))) return;
  if (mqttClient.publish(VALVE_STATUS_TOPIC, message, false)) {
    statusPending = false;
    Serial.print("MQTT valve status: ");
    Serial.println(message);
  }
}

void publishFlow(float flowRate) {
  char timestamp[21];
  if (!utcTimestamp(timestamp, sizeof(timestamp))) return;
  char message[256];
  const int length = snprintf(
      message, sizeof(message),
      "{\"device_id\":\"%s\",\"module\":\"%s\",\"timestamp\":\"%s\","
      "\"data\":{\"flow_rate_l_min\":%.2f,\"flow_total_l\":%.2f}}",
      DEVICE_ID, MODULE_ID, timestamp, flowRate, totalLiters);
  if (length <= 0 || length >= static_cast<int>(sizeof(message))) return;
  if (mqttClient.publish(FLOW_TOPIC, message, false)) {
    Serial.print("MQTT flow: ");
    Serial.println(message);
  }
}

void publishAlert(float flowRate) {
  char timestamp[21];
  if (!utcTimestamp(timestamp, sizeof(timestamp))) return;
  char message[256];
  const int length = snprintf(
      message, sizeof(message),
      "{\"device_id\":\"%s\",\"module\":\"%s\",\"timestamp\":\"%s\","
      "\"data\":{\"alert_type\":\"%s\",\"flow_rate_l_min\":%.2f,"
      "\"flow_total_l\":%.2f}}",
      DEVICE_ID, MODULE_ID, timestamp, alertKind, flowRate, totalLiters);
  if (length <= 0 || length >= static_cast<int>(sizeof(message))) return;
  if (mqttClient.publish(ALERT_TOPIC, message, false)) {
    alertPending = false;
    Serial.print("MQTT alert: ");
    Serial.println(message);
  }
}
