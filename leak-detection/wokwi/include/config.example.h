#pragma once

// Copier ce fichier vers config.h dans ce même dossier, puis remplir les
// paramètres fournis par l'équipe. config.h est ignoré par Git.
#define WIFI_SSID "Wokwi-GUEST"
#define WIFI_PASSWORD ""
#define MQTT_HOST ""
#define MQTT_PORT 8883
#define MQTT_USERNAME ""
#define MQTT_PASSWORD ""

// Certificat CA du broker en PEM. Ne pas utiliser setInsecure().
// Il peut être public ; ne jamais placer de clé privée ici.
#define MQTT_CA_CERT R"PEM()PEM"
