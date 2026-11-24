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
| `ma'a/site01/irrigation/soil` | ESP32 | Mesure |
| `ma'a/site01/irrigation/pump/command` | Node-RED | Commande |
| `ma'a/site01/irrigation/pump/status` | ESP32 | État |
| `ma'a/site01/leak/flow` | ESP32 | Mesure |
| `ma'a/site01/leak/alert` | Node-RED | Alerte |

Pour écouter tous les messages du projet :

`ma'a/site01/#`

Pour écouter uniquement le module irrigation :

`ma'a/site01/irrigation/#`

## 3. Structure JSON commune

Tous les messages utilisent une structure commune :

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

## 4. Formats JSON par topic

### 4.1 Mesure d'humidité du sol

**Topic :** `ma'a/site01/irrigation/soil`

**Émetteur :** ESP32 irrigation

```json
{
  "version": "1.0",
  "device_id": "esp32-irrigation-01",
  "module": "irrigation",
  "message_type": "measurement",
  "timestamp": "2026-11-24T18:30:00Z",
  "data": {
    "soil_moisture": 35,
    "unit": "%"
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
  "version": "1.0",
  "device_id": "esp32-leak-01",
  "module": "leak",
  "message_type": "measurement",
  "timestamp": "2026-11-24T18:32:00Z",
  "data": {
    "flow_rate": 2.5,
    "unit": "L/min"
  }
}
```

### 4.5 Alerte de fuite potentielle

**Topic :** `ma'a/site01/leak/alert`

**Émetteur :** Node-RED

```json
{
  "version": "1.0",
  "device_id": "esp32-leak-01",
  "module": "leak",
  "message_type": "alert",
  "timestamp": "2026-11-24T18:35:00Z",
  "data": {
    "alert_type": "possible_leak",
    "severity": "high",
    "flow_rate": 2.5,
    "unit": "L/min",
    "message": "Possible water leak detected"
  }
}
```

## 5. QoS retenus

| Type de message | QoS initial |
|---|---:|
| Mesure d'humidité du sol | 0 |
| Mesure du débit | 0 |
| Commande de pompe | 1 |
| État de la pompe | 1 |
| Alerte de fuite | 1 |

QoS 0 convient aux mesures périodiques, tandis que QoS 1 est privilégié pour les commandes et les alertes afin de réduire le risque de perte des messages.

## 6. Remarques

- Les timestamps sont exprimés en UTC au format ISO 8601.
- `device_id` identifie l'équipement source ou destinataire.
- Une commande de pompe ne garantit pas que la pompe a réellement démarré : l'ESP32 doit publier son état après exécution.
- Les formats définis constituent la version 1.0 du protocole de communication MA'A.
