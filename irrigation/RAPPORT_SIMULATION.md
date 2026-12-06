# Simulation du module d’irrigation à Marrakech

Les fonctions lues depuis le flux Node-RED actif ont été exécutées dans un contexte isolé avec des mesures et des réponses Open-Meteo fictives. Une horloge de simulation permet de vérifier les rappels de trois heures. Les sorties MQTT et InfluxDB ont été inspectées en mémoire. Les alertes Telegram contiennent la mention **SIMULATION**.

La pluie est annoncée si la probabilité maximale atteint 50 % ou si le cumul atteint 0,5 mm sur six heures. Un point fictif à 99 % et 20 mm situé hors de cette fenêtre est exclu du calcul.

## Résultats

23 cas conformes. 13 notifications générées. 13 acceptées par l’API Telegram.

| Nº | Situation | Horloge simulée | Humidité / ADC | Prévision (6 h) | Décision | Telegram |
|---:|---|---|---|---|---|---|
| 1 | Sol humide | T+0 h 00 | 80 % / 417 | 49 % / 0,4 mm | NE_PAS_ARROSER_SOL_HUMIDE | Acceptée (ID 35) |
| 2 | Sol humide maintenu pendant 3 h | T+3 h 00 | 80 % / 417 | 5 % / 0 mm | NE_PAS_ARROSER_SOL_HUMIDE | Aucune |
| 3 | Entrée en zone intermédiaire | T+3 h 01 | 45 % / 682 | Indisponible | ZONE_INTERMEDIAIRE | Aucune |
| 4 | Borne basse de la zone intermédiaire | T+3 h 02 | 30 % / 796 | Indisponible | ZONE_INTERMEDIAIRE | Aucune |
| 5 | Borne haute de la zone intermédiaire | T+3 h 03 | 60 % / 569 | Indisponible | ZONE_INTERMEDIAIRE | Aucune |
| 6 | Sol sec et pluie annoncée | T+0 h 00 | 20 % / 872 | 80 % / 2,6 mm | NE_PAS_ARROSER_PLUIE | Acceptée (ID 36) |
| 7 | Pluie toujours annoncée après 3 h | T+3 h 00 | 20 % / 872 | 80 % / 2,6 mm | NE_PAS_ARROSER_PLUIE | Aucune |
| 8 | Seuil de probabilité atteint | T+0 h 00 | 20 % / 872 | 50 % / 0,3 mm | NE_PAS_ARROSER_PLUIE | Acceptée (ID 37) |
| 9 | Seuil de cumul atteint | T+0 h 00 | 20 % / 872 | 40 % / 0,5 mm | NE_PAS_ARROSER_PLUIE | Acceptée (ID 38) |
| 10 | Sol sec, aucun seuil de pluie atteint | T+0 h 00 | 20 % / 872 | 49 % / 0,4 mm | ARROSER | Acceptée (ID 39) |
| 11 | Arrosage, une minute avant le rappel | T+2 h 59 | 20 % / 872 | 5 % / 0 mm | ARROSER | Aucune |
| 12 | Rappel d’arrosage après 3 h | T+3 h 00 | 20 % / 872 | 49 % / 0,4 mm | ARROSER | Acceptée (ID 40) |
| 13 | API en panne, cache encore valide | T+2 h 30 | 20 % / 872 | 10 % / 0 mm | ARROSER | Acceptée (ID 41) |
| 14 | Sol sec et météo expirée après 3 h | T+3 h 01 | 20 % / 872 | Indisponible | METEO_INDISPONIBLE | Acceptée (ID 42) |
| 15 | Météo expirée, une minute avant le rappel | T+6 h 00 | 20 % / 872 | Indisponible | METEO_INDISPONIBLE | Aucune |
| 16 | Rappel météo indisponible après 3 h | T+6 h 01 | 20 % / 872 | Indisponible | METEO_INDISPONIBLE | Acceptée (ID 43) |
| 17 | Météo rétablie avec pluie annoncée | T+6 h 02 | 20 % / 872 | 80 % / 2,6 mm | NE_PAS_ARROSER_PLUIE | Acceptée (ID 44) |
| 18 | Démarrage sans météo, avant 3 h | T+2 h 59 | 20 % / 872 | Indisponible | METEO_INDISPONIBLE | Aucune |
| 19 | Démarrage sans météo, après 3 h | T+3 h 01 | 20 % / 872 | Indisponible | METEO_INDISPONIBLE | Acceptée (ID 45) |
| 20 | Défaut capteur prioritaire sur la pluie | T+0 h 00 | 0 % / 1024 | 80 % / 2,6 mm | CAPTEUR_HORS_PLAGE | Acceptée (ID 46) |
| 21 | Défaut capteur, une minute avant le rappel | T+2 h 59 | 0 % / 1024 | 5 % / 0 mm | CAPTEUR_HORS_PLAGE | Aucune |
| 22 | Rappel de défaut capteur après 3 h | T+3 h 00 | 0 % / 1024 | 5 % / 0 mm | CAPTEUR_HORS_PLAGE | Acceptée (ID 47) |
| 23 | Capteur rétabli en zone intermédiaire | T+3 h 01 | 45 % / 682 | Indisponible | ZONE_INTERMEDIAIRE | Aucune |

## Exemple d’alerte de pluie

```text
🧪 SIMULATION — Cas 6 · Sol sec et pluie annoncée (T+0 h 00)
Alerte irrigation — NE_PAS_ARROSER_PLUIE
Lieu : Marrakech, Maroc
Humidité du sol : 20 % (sec)
Valeur brute du capteur : 872
Capteur hors plage : non — Alerte : oui
Météo Marrakech, prochaines 6 h : probabilité maximale 80 %, cumul prévu 2.6 mm.
Décision : Sol sec (< 30 %) mais pluie annoncée : ne pas arroser.
Heure fictive (UTC) : 2026-12-06T08:15:00.000Z
```

Les identifiants Telegram proviennent de la réponse du bot au moment des envois.
