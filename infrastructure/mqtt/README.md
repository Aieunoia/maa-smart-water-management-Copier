# MQTT – MA'A Smart Water Management

## 1. Objectif

MQTT est le protocole de communication utilisé pour échanger les données entre les équipements ESP32 et les services du système MA'A.

Le broker HiveMQ centralise les échanges. Node-RED reçoit les mesures, traite les données et envoie les commandes nécessaires.

## 2. Convention des topics

Tous les topics suivent cette structure :

`ma'a/site01/<module>/<fonction>`

- `ma'a` : nom du projet.
- `site01` : identifiant du site.
- `module` : irrigation ou détection des fuites.
- `fonction` : mesure, commande, état ou alerte.

### Liste officielle des topics

| Topic | Émetteur | Type |
|---|---|---|
| `ma'a/site01/sensors/soil` | NodeMCU ESP8266 irrigation | Mesure |
| `ma'a/site01/irrigation/decision` | Node-RED | Decision (Open-Meteo + soil) |
| `ma'a/site01/irrigation/pump/command` | Node-RED | Commande |
| `ma'a/site01/irrigation/pump/status` | ESP32 | État |
| `ma'a/site01/leak/flow` | ESP32 | Mesure |
| `ma'a/site01/leak/alert` | Node-RED | Alerte |
| `ma'a/site01/leak/valve/command` | Node-RED | Commande de fermeture |
| `ma'a/site01/leak/valve/status` | ESP32 | État de la vanne |

Pour écouter tous les messages du projet :

`ma'a/site01/#`

Pour écouter la mesure du sol :

`ma'a/site01/sensors/soil`

## 3. Structure JSON des messages

Les exemples d'irrigation ci-dessous conservent le format initial :

```json
{
  "version": "1.0",
  "device_id": "esp32-irrigation-01",
  "module": "irrigation",
  "message_type": "measurement",
  "timestamp": "2026-11-24T18:30:00Z",
  "data": {}
}
```

| Champ | Description |
|---|---|
| `version` | Version du format JSON |
| `device_id` | Identifiant de l'équipement |
| `module` | Module concerné |
| `message_type` | Nature du message |
| `timestamp` | Date et heure au format UTC |
| `data` | Données spécifiques au message |

Le module de détection des fuites utilise le format plus récent communiqué par
l'équipe : `device_id`, `module: "leak_detection"`, `timestamp` UTC et `data`.
Il n'ajoute pas `version` ni `message_type`. Le topic distingue la mesure, la
commande, l'alerte et l'état. Les exemples 4.4 à 4.7 suivent ce format.

## 4. Formats JSON par topic

### 4.1 Mesure d'humidité du sol

**Topic :** `ma'a/site01/sensors/soil`

**Émetteur :** NodeMCU ESP8266 irrigation

```json
{
  "device_id": "esp8266-irrigation-01",
  "module": "irrigation",
  "timestamp": "2026-12-05T18:30:00Z",
  "data": {
    "soil_moisture": 35,
    "soil_raw": 742,
    "soil_state": "intermediaire",
    "soil_fault": false,
    "alert": false
  }
}
```

### 4.2 Commande de la pompe

**Topic :** `ma'a/site01/irrigation/pump/command`

**Émetteur :** Node-RED

```json
{
  "version": "1.0",
  "device_id": "esp32-irrigation-01",
  "module": "irrigation",
  "message_type": "command",
  "timestamp": "2026-11-24T18:31:00Z",
  "data": {
    "action": "ON",
    "duration": 30,
    "unit": "seconds"
  }
}
```

### 4.3 État de la pompe

**Topic :** `ma'a/site01/irrigation/pump/status`

**Émetteur :** ESP32 irrigation

```json
{
  "version": "1.0",
  "device_id": "esp32-irrigation-01",
  "module": "irrigation",
  "message_type": "status",
  "timestamp": "2026-11-24T18:31:02Z",
  "data": {
    "pump_state": "ON"
  }
}
```

### 4.4 Mesure du débit d'eau

**Topic :** `ma'a/site01/leak/flow`

**Émetteur :** ESP32 détection des fuites

```json
{
  "device_id": "esp32-leak-01",
  "module": "leak_detection",
  "timestamp": "2026-12-01T22:00:00Z",
  "data": {
    "flow_rate_l_min": 2.5,
    "flow_total_l": 125.4
  }
}
```

### 4.5 Alerte de fuite potentielle

**Topic :** `ma'a/site01/leak/alert`

**Émetteur :** Node-RED

```json
{
  "device_id": "esp32-leak-01",
  "module": "leak_detection",
  "timestamp": "2026-11-24T18:35:00Z",
  "data": {
    "alert_type": "possible_leak",
    "severity": "high",
    "flow_rate_l_min": 2.5,
    "message": "Possible water leak detected"
  }
}
```

### 4.6 Commande de fermeture de la vanne

**Topic :** `ma'a/site01/leak/valve/command`

**Émetteur :** Node-RED (l'ESP32 détection des fuites s'abonne à ce topic)

```json
{
  "device_id": "esp32-leak-01",
  "module": "leak_detection",
  "timestamp": "2026-11-24T18:35:01Z",
  "data": {
    "action": "CLOSE",
    "command_id": "leak-valve-001"
  }
}
```

Pour cette première version, seule l'action `CLOSE` est définie. La commande
doit être publiée avec QoS 1 et `retain=false` ; l'ESP32 doit pouvoir traiter
sans effet supplémentaire une éventuelle répétition du même `command_id`.

### 4.7 État de la vanne

**Topic :** `ma'a/site01/leak/valve/status`

**Émetteur :** ESP32 détection des fuites (Node-RED s'abonne à ce topic)

```json
{
  "device_id": "esp32-leak-01",
  "module": "leak_detection",
  "timestamp": "2026-11-24T18:35:02Z",
  "data": {
    "valve_state": "CLOSED",
    "command_id": "leak-valve-001"
  }
}
```

`valve_state` vaut `OPEN` ou `CLOSED`. Dans Wokwi, cet état correspond à la
sortie commandée (LED bleue), sans confirmer la position mécanique d'une vraie
vanne. Une vérification physique demanderait un capteur de retour d'état.

## 5. QoS retenus

| Type de message | QoS initial |
|---|---:|
| Mesure d'humidité du sol | 0 |
| Mesure du débit | 0 |
| Commande de pompe | 1 |
| État de la pompe | 1 |
| Alerte de fuite | 1 |
| Commande de vanne | 1 |
| État de la vanne avec PubSubClient | 0 |

QoS 0 convient aux mesures périodiques, tandis que QoS 1 est privilégié pour les
commandes et les alertes afin de réduire le risque de perte des messages.
PubSubClient reçoit les commandes en QoS 1, mais ne publie qu'en QoS 0 :
l'ESP32 republie donc l'état courant de la vanne après chaque reconnexion.

## 6. Remarques

- Les timestamps sont exprimés en UTC au format ISO 8601.
- `device_id` identifie l'équipement source ou destinataire.
- Une commande de pompe ne garantit pas que la pompe a réellement démarré : l'ESP32 doit publier son état après exécution.
- Une commande de vanne ne garantit pas sa fermeture physique : l'ESP32 publie l'état de sa sortie après traitement, et une vraie confirmation demande un capteur de position.
- Les exemples d'irrigation gardent le format initial ; les exemples de fuite
  suivent le format plus récent communiqué par l'équipe.
