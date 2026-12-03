# Module de détection des fuites

Ce module appartient au dossier `leak-detection/`. Il simule un ESP32 dans Wokwi, publie ses mesures et alertes par MQTT chiffré vers Mosquitto, puis Node-RED envoie les notifications Telegram. Le stockage InfluxDB et le tableau de bord commun restent à intégrer avec l'équipe.

## Où commencer

1. Lire `mqtt-local/README.md` pour installer et démarrer un broker Mosquitto local avec TLS et authentification.
2. Copier `wokwi/include/config.example.h` en `wokwi/include/config.h`, puis renseigner le Wi-Fi, le broker, les identifiants et le certificat CA public. Ce fichier est ignoré par Git.
3. Lire `wokwi/README.md`, compiler avec `wokwi/build.cmd`, puis démarrer Wokwi depuis `wokwi/wokwi.toml`.
4. Lire `node-red/README.md` pour importer le flux, configurer le broker et démarrer Node-RED. Copier `node-red/telegram.env.example` dans `node-red/data/telegram.env` et renseigner son propre bot et son Chat ID.

Le flux Node-RED versionné contient les topics et les règles, mais aucun mot de passe ni token. Chaque membre utilise ses propres identifiants locaux. Aucun fichier du module d'irrigation ou de l'infrastructure commune n'est modifié ici.

## Démonstration rapide

Dans Wokwi, choisir NUIT, ouvrir le robinet, garder le débit sous 15 L/min et attendre 35 secondes. La LED rouge et un message Telegram doivent apparaître. Le bouton **Fermer la vanne** du message publie une commande MQTT ; la LED bleue et un second message Telegram confirment la fermeture si l'ESP32 est connecté. Au-dessus de 15 L/min la nuit, la fermeture est automatique après 35 secondes.
