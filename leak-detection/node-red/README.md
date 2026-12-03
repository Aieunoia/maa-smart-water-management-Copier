# Node-RED local — détection des fuites

Le flux partageable est `flows.json`. Il reçoit les mesures `ma'a/site01/leak/flow`, les alertes de l'ESP32 `ma'a/site01/leak/alert` et l'état `ma'a/site01/leak/valve/status`. Il publie une demande de fermeture sur `ma'a/site01/leak/valve/command` lorsqu'un utilisateur autorisé touche le bouton Telegram. Les formats existants des mesures et de l'état sont conservés.

## Installation sur un autre PC

Installer Node.js et Node-RED. Sur ce PC, Node-RED 5.0.10 est installé sur G: dans `runtime/`. Ce dossier et `data/` sont ignorés par Git. Importer `flows.json` dans l'éditeur Node-RED et adapter le broker `127.0.0.1:8883` si nécessaire. Copier le certificat CA public de son broker local dans `data/ca.cert.pem` et entrer ses identifiants MQTT dans la configuration du broker de Node-RED. Le flux utilise TLS et vérifie le certificat du serveur.

Créer `data/telegram.env` à partir de `telegram.env.example` avec son propre token de bot et son Chat ID. Ne pas publier ce fichier. Depuis ce dossier, démarrer Node-RED avec :

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\start.ps1
```

Ouvrir `http://127.0.0.1:1880`. Après modification de `data/telegram.env`, redémarrer Node-RED. Un seul programme doit appeler `getUpdates` pour ce bot.

## Fonctionnement

L'ESP32 décide quand l'alerte apparaît : 7 minutes simulées la nuit avec débit positif, ou 15 minutes simulées le jour avec débit supérieur à 15 L/min. Node-RED traduit l'événement `NIGHT_FLOW` ou `DAY_HIGH_FLOW` en message français. La règle complémentaire fondée sur l'heure réelle est présente dans le flux, mais son entrée est débranchée pour éviter des alertes contradictoires avec le commutateur JOUR/NUIT de Wokwi.

Une alerte Telegram affiche **Fermer la vanne**. Node-RED consulte les réponses toutes les 5 secondes, vérifie le Chat ID et refuse un bouton de plus de 10 minutes. Il publie `CLOSE` avec un `command_id` unique, QoS 1, sans `retain`. La réponse immédiate signifie « commande envoyée ». Le statut `CLOSED` de l'ESP32 déclenche ensuite une notification distincte. L'ESP32 doit être connecté au broker lorsque le bouton est pressé. Le flux ne stocke pas les commandes pour les rejouer plus tard.

## Tests et limites

La connexion TLS, les mesures, les alertes et l'envoi Telegram ont été testés localement. Le bouton Telegram a été pressé : Node-RED a validé le Chat ID et publié la commande MQTT. L'ESP32 était déconnecté lors de ce test ; la fermeture depuis le bouton jusqu'à la LED bleue reste à vérifier dans Wokwi. Un envoi Telegram a déjà expiré avec `ETIMEDOUT` ; le flux ne retente pas encore automatiquement cet envoi.

Le broker, le token et les certificats utilisés sur ce PC sont locaux et ne sont pas nécessaires au dépôt. InfluxDB et le tableau de bord seront ajoutés après accord sur les paramètres partagés avec l'équipe.
