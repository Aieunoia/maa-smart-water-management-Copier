#pragma once

#include "secrets.h"

#ifndef WIFI_SSID
#define WIFI_SSID ""
#endif
#ifndef WIFI_PASSWORD
#define WIFI_PASSWORD ""
#endif
#ifndef MQTT_HOST
#define MQTT_HOST ""
#endif
#ifndef MQTT_PORT
#define MQTT_PORT 8883
#endif
#ifndef MQTT_USERNAME
#define MQTT_USERNAME ""
#endif
#ifndef MQTT_PASSWORD
#define MQTT_PASSWORD ""
#endif
#ifndef MQTT_USE_TLS
#define MQTT_USE_TLS 1
#endif
#ifndef MQTT_CA_CERT
#define MQTT_CA_CERT ""
#endif
#ifndef MQTT_TLS_FINGERPRINT
#define MQTT_TLS_FINGERPRINT ""
#endif

// --- Broches ---
#define SOIL_PIN        A0           // sortie AO du module YL-38
#define ALERT_PIN       LED_BUILTIN  // LED integree (si LED externe : D6)
#define ALERT_ON        LOW          // LED integree = logique inversee (LED externe : HIGH)
#define ALERT_OFF       HIGH         // (LED externe : LOW)

// --- Calibration (etape C) : valeurs provisoires, a affiner ---
#define SOIL_DRY_RAW    1023         // valeur ADC maximale (a recalibrer sur la carte)
#define SOIL_WET_RAW    265          // mesure dans l'EAU
#define SOIL_DRY_PCT    30           // sol sec si pourcentage < 30
#define SOIL_WET_PCT    60           // sol humide si pourcentage > 60
#define SOIL_FAULT_LOW_RAW  5        // lecture proche de GND: capteur/cable a verifier
#define SOIL_FAULT_HIGH_RAW 1018     // lecture proche du maximum ADC: verifier/calibrer

// --- Cadence ---
#define PERIOD_MS       5000UL       // une mesure toutes les 5 s
