# Module de détection des fuites

Ce module appartient au dossier `leak-detection/`. Il simule un ESP32 dans Wokwi, publie ses mesures et alertes par MQTT chiffré vers le HiveMQ du projet, puis Node-RED prépare les notifications Telegram. Le stockage InfluxDB et le tableau de bord commun restent à intégrer avec l'équipe.

## Où commencer

1. Démarrer le projet `infrastructure/docker-compose.yml` avec Docker Desktop. Le broker HiveMQ TLS écoute sur le port `8883`.
2. Copier `wokwi/include/config.example.h` en `wokwi/include/config.h`, puis renseigner le Wi-Fi, `host.wokwi.internal`, le port `8883`, les identifiants HiveMQ du dispositif et le certificat public `infrastructure/certs/hivemq-cert-wokwi.pem`. Ce fichier est ignoré par Git.
3. Compiler avec `wokwi/build.cmd`, puis démarrer **Wokwi: Start Simulator** dans VS Code. `node wokwi/mqtt-smoke.js`, lancé depuis `leak-detection/`, vérifie séparément TLS et les droits MQTT locaux.
4. Le flux de fuite est à fusionner dans le Node-RED Docker existant, sans remplacer le flux d'irrigation. Lire `node-red/README.md`. Le certificat est monté en lecture seule dans Node-RED à `/data/hivemq-ca.pem`.

Le flux Node-RED versionné contient les topics et les règles, mais aucun mot de passe ni token. Chaque membre utilise ses propres identifiants locaux. L'ancien mode Mosquitto reste documenté dans `mqtt-local/README.md` pour référence.

## Droits HiveMQ nécessaires

Dans le realm privé de HiveMQ, le compte ESP32 doit pouvoir publier sur
`ma'a/site01/leak/flow`, `ma'a/site01/leak/alert` et
`ma'a/site01/leak/valve/status`, puis s'abonner à
`ma'a/site01/leak/valve/command`. Le compte Node-RED a besoin des droits
inverses sur ces quatre sujets. Conserver les droits d'irrigation déjà présents.
Après une modification du realm, redémarrer HiveMQ et confirmer les droits avec
`node wokwi/mqtt-smoke.js` depuis `leak-detection/`. Ce test utilise
`wokwi/include/config.h` sans afficher ses identifiants.

Le simulateur peut négocier TLS plus lentement qu'un client PC. Dans la
configuration privée `infrastructure/config.xml`, le `tls-tcp-listener`
utilise `<handshake-timeout>120000</handshake-timeout>` (millisecondes)
pour éviter la limite HiveMQ par défaut de 10 secondes. Redémarrer HiveMQ
après cette modification.

## Démonstration rapide

Dans Wokwi, choisir NUIT, ouvrir le robinet, garder le débit sous 15 L/min et attendre 35 secondes. La LED rouge et un message Telegram doivent apparaître. Le bouton **Fermer la vanne** du message publie une commande MQTT ; la LED bleue et un second message Telegram confirment la fermeture si l'ESP32 est connecté. Au-dessus de 15 L/min la nuit, la fermeture est automatique après 35 secondes.
