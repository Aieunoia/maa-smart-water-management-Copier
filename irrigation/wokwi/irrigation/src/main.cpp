#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <LittleFS.h>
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
constexpr unsigned long MQTT_QUEUE_FLUSH_MS = 250UL;
constexpr size_t MQTT_QUEUE_MAX_BYTES = 96 * 1024;
constexpr char MQTT_QUEUE_PATH[] = "/mqtt-queue.jsonl";
constexpr char MQTT_QUEUE_TEMP_PATH[] = "/mqtt-queue.tmp";
constexpr time_t VALID_TIME_EPOCH = 1577836800;  // 2020-01-01 UTC

PubSubClient mqttClient(networkClient);
unsigned long lastRead = 0;
unsigned long lastWiFiAttempt = 0;
unsigned long lastMqttAttempt = 0;
unsigned long lastTimeNotice = 0;
unsigned long lastQueueFlush = 0;
unsigned long lastQueueFullNotice = 0;
bool ntpStarted = false;
bool queueReady = false;

// Read one complete JSONL record. An unfinished record at EOF is ignored so a
// reset during a flash write cannot poison every later replay attempt.
bool readQueueLine(File &file, char *output, size_t outputSize,
                   bool &complete) {
  size_t length = 0;
  bool tooLong = false;
  complete = false;
  while (file.available()) {
    const char value = static_cast<char>(file.read());
    if (value == '\n') {
      complete = true;
      break;
    }
    if (value != '\r') {
      if (length + 1 < outputSize) {
        output[length++] = value;
      } else {
        tooLong = true;
      }
    }
  }
  output[length] = '\0';
  return complete && !tooLong && length > 0;
}

bool initializeQueue() {
  if (!LittleFS.begin()) {
    Serial.println("LittleFS mount failed; offline MQTT queue unavailable.");
    return false;
  }

  // A reset between removing the old queue and renaming the compacted copy is
  // recoverable: use the completed temporary file if the queue path is absent.
  if (LittleFS.exists(MQTT_QUEUE_TEMP_PATH)) {
    if (!LittleFS.exists(MQTT_QUEUE_PATH)) {
      if (!LittleFS.rename(MQTT_QUEUE_TEMP_PATH, MQTT_QUEUE_PATH)) {
        Serial.println("Could not recover temporary MQTT queue; queue disabled.");
        return false;
      }
    } else {
      LittleFS.remove(MQTT_QUEUE_TEMP_PATH);
    }
  }

  Serial.printf("LittleFS ready; MQTT queue limit is %u KiB.\n",
                static_cast<unsigned>(MQTT_QUEUE_MAX_BYTES / 1024));
  return true;
}

bool enqueueMessage(const char *message) {
  if (!queueReady) return false;

  const size_t messageLength = strlen(message);
  size_t currentSize = 0;
  if (LittleFS.exists(MQTT_QUEUE_PATH)) {
    File existing = LittleFS.open(MQTT_QUEUE_PATH, "r");
    if (!existing) return false;
    currentSize = existing.size();
    existing.close();
  }
  if (messageLength + 1 > 512 ||
      currentSize + messageLength + 1 > MQTT_QUEUE_MAX_BYTES) {
    const unsigned long now = millis();
    if (now - lastQueueFullNotice >= 60000UL) {
      lastQueueFullNotice = now;
      Serial.println("MQTT offline queue full; newest measurement dropped.");
    }
    return false;
  }

  File queue = LittleFS.open(MQTT_QUEUE_PATH, "a");
  if (!queue) {
    Serial.println("Could not open LittleFS MQTT queue for append.");
    return false;
  }
  const size_t written = queue.print(message);
  const size_t newlineWritten = queue.print('\n');
  queue.close();
  if (written != messageLength || newlineWritten != 1) {
    Serial.println("LittleFS MQTT queue write was incomplete.");
    return false;
  }
  return true;
}

bool queueHasPendingMessages() {
  if (!queueReady || !LittleFS.exists(MQTT_QUEUE_PATH)) return false;
  File queue = LittleFS.open(MQTT_QUEUE_PATH, "r");
  if (!queue) return true;
  const bool pending = queue.size() > 0;
  queue.close();
  return pending;
}

bool removeQueueHead() {
  File input = LittleFS.open(MQTT_QUEUE_PATH, "r");
  if (!input) return false;

  char line[512];
  bool complete = false;
  readQueueLine(input, line, sizeof(line), complete);  // discard sent record
  if (!complete) {
    input.close();
    LittleFS.remove(MQTT_QUEUE_PATH);
    Serial.println("Discarded incomplete MQTT queue record.");
    return true;
  }

  File output = LittleFS.open(MQTT_QUEUE_TEMP_PATH, "w");
  if (!output) {
    input.close();
    Serial.println("Could not compact LittleFS MQTT queue.");
    return false;
  }

  bool copyOk = true;
  while (input.available()) {
    const bool validLine = readQueueLine(input, line, sizeof(line), complete);
    if (!complete) break;  // discard a partial tail left by a reset/write fault
    if (!validLine) continue;
    const size_t length = strlen(line);
    if (output.print(line) != length || output.print('\n') != 1) {
      copyOk = false;
      break;
    }
  }
  input.close();
  const bool hasRemainingMessages = output.size() > 0;
  output.close();
  if (!copyOk) {
    LittleFS.remove(MQTT_QUEUE_TEMP_PATH);
    Serial.println("LittleFS MQTT queue compaction failed; record retained.");
    return false;
  }

  if (!LittleFS.remove(MQTT_QUEUE_PATH)) {
    Serial.println("Could not replace LittleFS MQTT queue; record retained.");
    return false;
  }
  if (!hasRemainingMessages) {
    LittleFS.remove(MQTT_QUEUE_TEMP_PATH);
    return true;
  }
  if (!LittleFS.rename(MQTT_QUEUE_TEMP_PATH, MQTT_QUEUE_PATH)) {
    Serial.println("MQTT queue replacement deferred; reset recovers its temp file.");
    queueReady = false;
    return false;
  }
  return true;
}

void flushOneQueuedMessage(unsigned long now) {
  if (!queueReady || !mqttClient.connected() ||
      now - lastQueueFlush < MQTT_QUEUE_FLUSH_MS ||
      !LittleFS.exists(MQTT_QUEUE_PATH)) {
    return;
  }
  lastQueueFlush = now;

  File queue = LittleFS.open(MQTT_QUEUE_PATH, "r");
  if (!queue) return;
  if (queue.size() == 0) {
    queue.close();
    LittleFS.remove(MQTT_QUEUE_PATH);
    return;
  }
  char message[512];
  bool complete = false;
  const bool validLine = readQueueLine(queue, message, sizeof(message), complete);
  queue.close();
  if (!complete) {
    LittleFS.remove(MQTT_QUEUE_PATH);  // only a partial tail remains
    Serial.println("Discarded incomplete MQTT queue tail.");
    return;
  }
  if (!validLine) {
    Serial.println("Invalid MQTT queue entry; removing it.");
    removeQueueHead();
    return;
  }

  if (!mqttClient.publish(MQTT_TOPIC, message, false)) {
    Serial.println("MQTT backlog publish failed; keeping queue entry.");
    return;
  }
  if (removeQueueHead()) Serial.println("One queued MQTT measurement replayed.");
}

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

void queueSoil(int raw, int percent, bool fault, bool alert) {
  if (!mqttConfigured()) return;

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
  if (mqttClient.connected() && !queueHasPendingMessages()) {
    if (mqttClient.publish(MQTT_TOPIC, message, false)) {
      Serial.println("MQTT soil measurement published.");
      return;
    }
    Serial.println("MQTT publish failed; saving measurement locally.");
  }

  if (queueReady && enqueueMessage(message)) {
    Serial.println("Soil measurement saved to LittleFS MQTT queue.");
  } else if (!mqttClient.connected()) {
    Serial.println("Measurement not queued; LittleFS is unavailable or full.");
  }
}
}  // namespace

void setup() {
  Serial.begin(115200);
  queueReady = initializeQueue();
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
  flushOneQueuedMessage(now);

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
    queueSoil(raw, percent, fault, alert);
  }
  delay(1);
}
