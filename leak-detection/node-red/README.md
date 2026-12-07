# Node-RED local — détection des fuites

Le flux partageable est `flows.json`. Il reçoit les mesures `ma'a/site01/leak/flow`, les alertes de l'ESP32 `ma'a/site01/leak/alert` et l'état `ma'a/site01/leak/valve/status`. Il publie une demande de fermeture sur `ma'a/site01/leak/valve/command` lorsqu'un utilisateur autorisé touche le bouton Telegram. Les formats existants des mesures et de l'état sont conservés.

## Installation sur un autre PC

Avec le projet Docker Compose, utiliser le Node-RED existant sur `http://127.0.0.1:1880`. Le flux `flows.json` est prêt pour HiveMQ sur `hivemq:8883` avec le certificat monté à `/data/hivemq-ca.pem`. Importer uniquement les nœuds de fuite et réutiliser le broker HiveMQ déjà configuré si celui-ci possède les bons identifiants. Ne pas écraser l'onglet d'irrigation ni le volume `node_red_data`. Le flux utilise TLS et vérifie le certificat du serveur.

Pour les alertes de fuite et d'irrigation, utiliser le meme bot Telegram personnel : `TELEGRAM_BOT_TOKEN` et `TELEGRAM_CHAT_ID` dans `infrastructure/.env` (ignore par Git). Apres modification, redemarrer Node-RED avec `docker compose -f infrastructure/docker-compose.yml up -d --no-deps --force-recreate node-red`. Ne pas publier le token. Un seul programme doit appeler `getUpdates` pour ce bot.

L'ancien lancement autonome avec `data/telegram.env` reste possible pour comparer avec l'ancien PC :

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\start.ps1
```

Il ne faut pas lancer cette instance autonome en même temps que le Node-RED Docker sur le port `1880`.

Si Node-RED affiche `Waiting for missing types to be registered: influxdb`,
le flux d'irrigation existant empêche le démarrage normal des deux onglets.
Installer `node-red-contrib-influxdb@0.7.0` dans le volume persistant
`/data`, puis redémarrer le service Node-RED. Sur ce PC, le paquet a été
installé avec `docker exec -u node-red maa-node-red npm install --prefix /data node-red-contrib-influxdb@0.7.0 --no-audit --no-fund`.

## Fonctionnement

L'ESP32 décide quand l'alerte apparaît : 7 minutes simulées la nuit avec débit positif, ou 15 minutes simulées le jour avec débit supérieur à 15 L/min. Node-RED traduit l'événement `NIGHT_FLOW` ou `DAY_HIGH_FLOW` en message français. La règle complémentaire fondée sur l'heure réelle est présente dans le flux, mais son entrée est débranchée pour éviter des alertes contradictoires avec le commutateur JOUR/NUIT de Wokwi.

Une alerte Telegram affiche **Fermer la vanne**. Node-RED consulte les réponses toutes les 5 secondes, vérifie le Chat ID et refuse un bouton de plus de 10 minutes. Il publie `CLOSE` avec un `command_id` unique, QoS 1, sans `retain`. La réponse immédiate signifie « commande envoyée ». Le statut `CLOSED` de l'ESP32 déclenche ensuite une notification distincte. L'ESP32 doit être connecté au broker lorsque le bouton est pressé. Le flux ne stocke pas les commandes pour les rejouer plus tard.

## Tests et limites

La connexion TLS, les mesures, les alertes et l'envoi Telegram ont été testés localement. Le bouton Telegram a été pressé : Node-RED a validé le Chat ID et publié la commande MQTT. L'ESP32 était déconnecté lors de ce test ; la fermeture depuis le bouton jusqu'à la LED bleue reste à vérifier dans Wokwi. Un envoi Telegram a déjà expiré avec `ETIMEDOUT` ; le flux ne retente pas encore automatiquement cet envoi.

Le broker, le token et les certificats utilisés sur ce PC sont locaux et ne sont pas nécessaires au dépôt. InfluxDB et le tableau de bord seront ajoutés après accord sur les paramètres partagés avec l'équipe.
