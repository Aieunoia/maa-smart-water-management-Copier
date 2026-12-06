#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <time.h>

#include "config.h"

#if MQTT_USE_TLS
#include <WiFiClientSecureBearSSL.h>
BearSSL::WiFiClientSecure networkClient;
BearSSL::X509List mqttTrustAnchor(MQTT_CA_CERT);
#else
WiFiClient networkClient;
#endif

#include <PubSubClient.h>

namespace {
constexpr char DEVICE_ID[] = "esp8266-irrigation-01";
constexpr char MQTT_TOPIC[] = "ma'a/site01/sensors/soil";
constexpr unsigned long WIFI_RETRY_MS = 10000UL;
constexpr unsigned long MQTT_RETRY_MS = 5000UL;
constexpr time_t VALID_TIME_EPOCH = 1577836800;  // 2020-01-01 UTC

PubSubClient mqttClient(networkClient);
unsigned long lastRead = 0;
unsigned long lastWiFiAttempt = 0;
unsigned long lastMqttAttempt = 0;
unsigned long lastTimeNotice = 0;
bool ntpStarted = false;

int readSoilRaw() {
  long sum = 0;
  for (int i = 0; i < 10; ++i) {
    sum += analogRead(SOIL_PIN);
    delay(5);
  }
  return sum / 10;
}

int soilPercent(int raw) {
  return constrain(map(raw, SOIL_DRY_RAW, SOIL_WET_RAW, 0, 100), 0, 100);
}

bool soilFault(int raw) {
  return raw <= SOIL_FAULT_LOW_RAW || raw >= SOIL_FAULT_HIGH_RAW;
}

const char *soilState(int percent) {
  if (percent < SOIL_DRY_PCT) return "sec";
  if (percent > SOIL_WET_PCT) return "humide";
  return "intermediaire";
}

bool utcTimestamp(char *output, size_t outputSize) {
  if (time(nullptr) < VALID_TIME_EPOCH) return false;
  time_t now = time(nullptr);
  struct tm utc;
  gmtime_r(&now, &utc);
  return strftime(output, outputSize, "%Y-%m-%dT%H:%M:%SZ", &utc) != 0;
}

bool mqttConfigured() {
  if (!WIFI_SSID[0] || !MQTT_HOST[0] || !MQTT_USERNAME[0] ||
      !MQTT_PASSWORD[0]) {
    return false;
  }
#if MQTT_USE_TLS
  return MQTT_CA_CERT[0] != '\0' || MQTT_TLS_FINGERPRINT[0] != '\0';
#else
  return true;
#endif
}

void startWiFi() {
  if (!WIFI_SSID[0]) {
    Serial.println("Wi-Fi not configured; sensor readings stay local.");
    return;
  }
  WiFi.mode(WIFI_STA);
  WiFi.persistent(false);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  lastWiFiAttempt = millis();
  Serial.println("Connecting to Wi-Fi...");
}

void maintainNetwork(unsigned long now) {
  if (!mqttConfigured()) return;

  if (WiFi.status() != WL_CONNECTED) {
    if (now - lastWiFiAttempt >= WIFI_RETRY_MS) {
      lastWiFiAttempt = now;
      WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
      Serial.println("Wi-Fi reconnecting...");
    }
    return;
  }

  if (!ntpStarted) {
    configTime(0, 0, "pool.ntp.org", "time.nist.gov");
    ntpStarted = true;
    Serial.println("Wi-Fi connected; syncing UTC time.");
  }

  if (!mqttClient.connected()) {
#if MQTT_USE_TLS
    if (MQTT_CA_CERT[0] && time(nullptr) < VALID_TIME_EPOCH) {
      if (now - lastTimeNotice >= WIFI_RETRY_MS) {
        lastTimeNotice = now;
        Serial.println("Waiting for network time before TLS MQTT connection.");
      }
      return;
    }
#endif
    if (now - lastMqttAttempt < MQTT_RETRY_MS) return;
    lastMqttAttempt = now;
    if (mqttClient.connect(DEVICE_ID, MQTT_USERNAME, MQTT_PASSWORD)) {
      Serial.println("MQTT connected.");
    } else {
      Serial.printf("MQTT connection failed, state=%d\n", mqttClient.state());
    }
    return;
  }

  mqttClient.loop();
}

void publishSoil(int raw, int percent, bool fault, bool alert) {
  if (!mqttClient.connected()) return;

  char message[384];
  char timestamp[21];
  int length;
  if (utcTimestamp(timestamp, sizeof(timestamp))) {
    length = snprintf(
        message, sizeof(message),
        "{\"device_id\":\"%s\",\"module\":\"irrigation\","
        "\"timestamp\":\"%s\",\"data\":{\"soil_moisture\":%d,"
        "\"soil_raw\":%d,\"soil_state\":\"%s\",\"soil_fault\":%s,"
        "\"alert\":%s}}",
        DEVICE_ID, timestamp, percent, raw, soilState(percent),
        fault ? "true" : "false", alert ? "true" : "false");
  } else {
    length = snprintf(
        message, sizeof(message),
        "{\"device_id\":\"%s\",\"module\":\"irrigation\","
        "\"data\":{\"soil_moisture\":%d,\"soil_raw\":%d,"
        "\"soil_state\":\"%s\",\"soil_fault\":%s,\"alert\":%s}}",
        DEVICE_ID, percent, raw, soilState(percent),
        fault ? "true" : "false", alert ? "true" : "false");
  }

  if (length <= 0 || length >= static_cast<int>(sizeof(message))) return;
  if (mqttClient.publish(MQTT_TOPIC, message, false)) {
    Serial.println("MQTT soil measurement published.");
  } else {
    Serial.println("MQTT publish failed; next sample will retry.");
  }
}
}  // namespace

void setup() {
  Serial.begin(115200);
  pinMode(ALERT_PIN, OUTPUT);
  digitalWrite(ALERT_PIN, ALERT_OFF);

  mqttClient.setServer(MQTT_HOST, MQTT_PORT);
  mqttClient.setBufferSize(512);
  mqttClient.setKeepAlive(30);
#if MQTT_USE_TLS
  if (MQTT_CA_CERT[0]) {
    networkClient.setTrustAnchors(&mqttTrustAnchor);
  } else if (MQTT_TLS_FINGERPRINT[0]) {
    networkClient.setFingerprint(MQTT_TLS_FINGERPRINT);
  }
#endif

  if (mqttConfigured()) {
    startWiFi();
  } else {
    Serial.println("MQTT credentials incomplete; sensor readings stay local.");
  }
}

void loop() {
  const unsigned long now = millis();
  maintainNetwork(now);

  if (now - lastRead >= PERIOD_MS) {
    lastRead = now;
    const int raw = readSoilRaw();
    const int percent = soilPercent(raw);
    const bool fault = soilFault(raw);
    const bool alert = (percent < SOIL_DRY_PCT) || fault;

    digitalWrite(ALERT_PIN, alert ? ALERT_ON : ALERT_OFF);
    Serial.printf(
        "{\"soil_raw\":%d,\"soil_pct\":%d,\"soil_state\":\"%s\","
        "\"soil_fault\":%s,\"alert\":%s}\n",
        raw, percent, soilState(percent), fault ? "true" : "false",
        alert ? "true" : "false");
    publishSoil(raw, percent, fault, alert);
  }
  delay(1);
}
