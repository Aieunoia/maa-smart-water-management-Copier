
#include <Arduino.h>
#include <time.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include "secrets.h"

// ==================== CONFIGURATION WIFI ====================

const char *WIFI_SSID = "Wokwi-GUEST";
const char *WIFI_PASSWORD = "";

// ==================== CERTIFICAT CA HIVEMQ ====================

const char *MQTT_CA_CERT = R"EOF(
-----BEGIN CERTIFICATE-----
MIIC/zCCAeegAwIBAgIJALxDlBGTlQ7OMA0GCSqGSIb3DQEBDAUAMBExDzANBgNV
BAMTBmhpdmVtcTAeFw0yNjExMjYxOTI0NDdaFw0yNzExMjYxOTI0NDdaMBExDzAN
BAMTBmhpdmVtcTCCASIwDQYJKoZIhvcNAQEBBQADggEPADCCAQoCggEBAMWz
sxMzQbdPTDmGp0yfv67Bc8c1i9ghKMG7/hOiHBQ41A6m8UQtIzhN1EX5ju6pgg2F
4/1h+59u6PWLUX5FxIDIyGDf0xeblaM9xmilE3qiQBes0QCV8/6Vbk/cxybHMN9p
ZrJrmbNyK6YF6OonI+4pFPyOHYrMBRfTodhsTT8MD7DpnO6Y7ftjCG76qHi0D81r
zA+Dy6LF8uPPp3BOvOrawLbxYmqjMneoUK6fD51amptu1e6Uiz2EP4w4bVOMV9Sc
21oPSTyxplBIblTUdifeq59/ILSKH+BwL/oGhVcUPWZMcdmYjniuiIsgfvSlcgkB
fVnwK2hbhNpSi8cRiAUCAwEAAaNaMFgwHQYDVR0OBBYEFFb2lxfnk3Ev2H9B5ZOb
3l8xaP11MDcGA1UdEQQwMC6CBmhpdmVtcYIJbG9jYWxob3N0ghNob3N0Lndva3dp
LmludGVybmFshwR/AAABMA0GCSqGSIb3DQEBDAUAA4IBAQA/NTVKxVIo/1qckbod
itW+g6g2GvTUFp/g/lSssABiZnopLfpUoevSDm4wRqd58o+4dMENO6uyAd9XqnuY
POpC23YP3dCMuHRWseP/iyl31qPnuca7O4RlS8g/ddqEdotoj3uEcnwmhx1JhBdA
j0PPKV5F7T5R79jXNXI2ycfGNhOsWNU9pQIIs7TRJYNJRnounIfNHw2EOZTLFspV
Pzzmsb8IBQuYO7A141+ccD9Gw95smYS0iyvwksyPNrky1rr2OTIOeWah5jJ3sW85
MALlBZ6EgH4ZyMpueTy6bKILT9IBo6T2eGDw4W3abT6F5OLWfEvcjtl/xIcKy76/
soP4
-----END CERTIFICATE-----
)EOF";

// ==================== CONFIGURATION MQTT ====================

const char *MQTT_SERVER = "host.wokwi.internal";
const int MQTT_PORT = 8883;

const char *MQTT_TOPIC = "ma'a/site01/sensors/soil";

WiFiClientSecure espClient;
PubSubClient mqttClient(espClient);

unsigned long lastPublish = 0;
const unsigned long PUBLISH_INTERVAL = 5000;

// ==================== CONNEXION WIFI ====================

void connectWiFi()
{
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD, 6);

    Serial.println("Connexion au WiFi...");

    while (WiFi.status() != WL_CONNECTED)
    {
        delay(200);
    }

    Serial.println("WiFi connecte !");
}

// ==================== SYNCHRONISATION HORLOGE ====================

void synchronizeTime()
{
    configTime(0, 0, "pool.ntp.org", "time.nist.gov");

    Serial.println("Synchronisation de l'heure...");

    struct tm timeinfo;

    if (getLocalTime(&timeinfo, 10000))
    {
        Serial.println("Heure synchronisee !");
    }
    else
    {
        Serial.println("Echec synchronisation de l'heure !");
    }
}

// ==================== CONNEXION MQTT ====================

void reconnectMQTT()
{
    while (!mqttClient.connected())
    {
        Serial.println("Connexion a HiveMQ...");

        if (mqttClient.connect(
                "wokwi-esp32-site01",
                MQTT_USERNAME,
                MQTT_PASSWORD))
        {
            Serial.println("MQTT connecte !");
        }
        else
        {
            Serial.print("Echec MQTT, code : ");
            Serial.println(mqttClient.state());

            delay(2000);
        }
    }
}

// ==================== INITIALISATION ====================

void setup()
{
    Serial.begin(115200);

    connectWiFi();

    synchronizeTime();

    espClient.setCACert(MQTT_CA_CERT);

    mqttClient.setServer(MQTT_SERVER, MQTT_PORT);

    Serial.println("Systeme MA'A initialise !");
}

// ==================== BOUCLE PRINCIPALE ====================

void loop()
{
    if (WiFi.status() != WL_CONNECTED)
    {
        connectWiFi();
    }

    if (!mqttClient.connected())
    {
        reconnectMQTT();
    }

    mqttClient.loop();

    if (millis() - lastPublish >= PUBLISH_INTERVAL)
    {
        lastPublish = millis();

        // Simulation du taux d'humidite du sol
        int soilMoisture = random(20, 90);

        char message[100];

        snprintf(
            message,
            sizeof(message),
            "{\"soil_moisture\":%d}",
            soilMoisture
        );

        if (mqttClient.publish(MQTT_TOPIC, message))
        {
            Serial.print("Message publie : ");
            Serial.println(message);
        }
        else
        {
            Serial.println("Erreur de publication !");
        }
    }
}
