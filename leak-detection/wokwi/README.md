# Simulation de détection des fuites

Le schéma `diagram.json` place les commandes à gauche, l'ESP32 au centre et
les voyants à droite. Le potentiomètre simule le débit d'eau. La LED bleue
représente la fermeture d'une vanne. Il n'y a pas encore de vrai capteur de
débit ni de vanne physique.

## Lancer la simulation

1. Ouvrir le dossier `leak-detection/wokwi` dans VS Code.
2. Dans un terminal PowerShell ouvert dans ce dossier, lancer `.\build.cmd`.
   Cette commande compile le programme avec PlatformIO et conserve les outils
   de compilation dans le dossier local `.platformio/`.
3. Ouvrir la palette de commandes de VS Code et choisir
   **Wokwi: Start Simulator**.
4. Tourner le bouton **DÉBIT** au-dessus de zéro, puis placer **ROBINET** sur
   **OUVERT** (à droite).
5. Observer les trois voyants et le moniteur série. Pour recommencer un essai,
   replacer **ROBINET** sur **FERMÉ** (à gauche) : le compteur, l'alerte et
   l'état de la vanne sont réinitialisés.

## Scénarios à essayer

Pour raccourcir la démonstration, **5 secondes réelles représentent 1 minute
simulée**. La constante `DEMO_MS_PER_MINUTE` dans `src/main.cpp` définit cette
vitesse. Le volume total d'eau suit également cette horloge accélérée.

| Scénario | Manipulation | Résultat attendu |
|---|---|---|
| Alerte de nuit | Choisir NUIT, ouvrir le robinet, régler le débit sous 15 L/min et attendre 35 secondes. | La LED rouge s'allume ; la vanne reste ouverte. |
| Fermeture automatique de nuit | Choisir NUIT, ouvrir le robinet, régler le débit au-dessus de 15 L/min et attendre 35 secondes. | Les LED rouge et bleue s'allument ; le débit mesuré devient nul. |
| Alerte de jour | Choisir JOUR, ouvrir le robinet, régler le débit au-dessus de 15 L/min et attendre 75 secondes. | La LED rouge s'allume ; la vanne reste ouverte. |
| Fermeture commandée de jour | Après l'alerte de jour, appuyer sur **FERMER VIA APPLI**. | La LED bleue s'allume ; le débit mesuré devient nul. |

Le commutateur **PÉRIODE** simule la plage horaire de 02 h 30 à 05 h 30.
Il reste un choix manuel pour la démonstration, même lorsque le Wi-Fi est
configuré. L'horloge UTC obtenue par le réseau sert aux dates des messages MQTT.
Si le NTP virtuel de Wokwi ne répond pas, `build.cmd` fournit une heure UTC
de secours après 15 secondes simulées. Cette heure vient de la compilation :
recompiler juste avant une démonstration pour éviter des horodatages décalés.
La vérification du certificat TLS reste activée.
Le bouton **FERMER VIA APPLI** simule une future commande de l'application.
Le texte série `Telegram later` est ancien : l'alerte est maintenant publiée sur MQTT et Node-RED peut envoyer la notification Telegram. Le code et les messages série restent en anglais.

Selon notre interprétation de la note manuscrite, la règle de nuit déclenche
une alerte après 7 minutes d'écoulement et ferme automatiquement la vanne si
le débit dépasse ensuite 15 L/min. La règle de jour déclenche une alerte après
15 minutes si le débit dépasse 15 L/min ; la fermeture est demandée avec le
bouton qui simule l'application. Ces règles sont à confirmer avec le groupe
avant de connecter une vraie vanne.

## Connexion MQTT sécurisée

Le programme conserve la simulation locale si les paramètres MQTT ne sont pas
renseignés. Pour activer la connexion :

1. Copier `include/config.example.h` vers `include/config.h` dans ce dossier.
   Ce dernier fichier est ignoré par Git.
2. Renseigner le nom du réseau Wi-Fi, l'adresse du broker **sans** `mqtt://`,
   le port TLS `8883`, le nom d'utilisateur, le mot de passe et le certificat
   CA fourni par l'équipe. Dans Wokwi, le Wi-Fi simulé est `Wokwi-GUEST`.
   Pour un broker sur ce PC, l'adresse vue depuis Wokwi peut être
   `host.wokwi.internal` ; pour HiveMQ Cloud, utiliser le nom de son cluster.
3. Relancer `.\build.cmd`, puis le simulateur. Le programme tente de se
   reconnecter automatiquement si le Wi-Fi ou MQTT est perdu.

Après la synchronisation UTC, l'ESP32 publie toutes les 5 secondes sur
`ma'a/site01/leak/flow` le format récent de l'équipe :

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

L'ESP32 s'abonne à `ma'a/site01/leak/valve/command` et accepte une commande
JSON ciblée sur `esp32-leak-01` avec `data.action = "CLOSE"` et un `command_id`.
Il allume alors la LED bleue et publie son état sur
`ma'a/site01/leak/valve/status`. Il republie cet état après reconnexion.
La commande entrante utilise QoS 1 ; avec PubSubClient, les mesures et l'état
sortants utilisent QoS 0. La LED représente uniquement une sortie commandée,
pas la confirmation mécanique d'une vanne réelle.

PlatformIO compile `src/main.cpp` selon `platformio.ini`. Wokwi charge le
programme compilé grâce à `wokwi.toml`. Ne pas publier de mots de passe ni de
clés privées.

## Anciens essais avec Mosquitto

Cette section conserve les résultats de l'ancien PC. Dans le projet intégré,
le broker est HiveMQ et `include/config.h` doit contenir son certificat et
ses propres identifiants.

Sur ce PC, `include/config.h` a été créé localement avec `host.wokwi.internal`,
le port TLS `8883`, les identifiants du broker et son certificat CA public. Ce
fichier est ignoré par Git. Les clés privées et le fichier des identifiants
restent dans `G:\Apps\Mosquitto\local`, hors du dépôt.

Après `.\build.cmd`, démarrer `Wokwi: Start Simulator` dans VS Code. Ouvrir le
robinet simulé et observer les messages sur `ma'a/site01/leak/flow` avec MQTTX.
L'essai du 3 décembre 2026 a reçu un débit de `2.50 L/min` et un total croissant
dans le format JSON convenu. Le broker a confirmé une connexion TLS de
`esp32-leak-01` et son abonnement au sujet de commande.

Une commande JSON avec `device_id: "esp32-leak-01"`,
`module: "leak_detection"`, `data.action: "CLOSE"` et un `data.command_id`
unique a été envoyée sur `ma'a/site01/leak/valve/command`, avec QoS 1 et sans
`retain`. Le sujet `ma'a/site01/leak/valve/status` a répondu avec
`valve_state: "CLOSED"` et le même `command_id`. Le débit publié est ensuite
passé à `0.00 L/min` et la LED bleue s'est allumée.

La reconnexion automatique **dans la même session Wokwi** après redémarrage du
broker n'a pas été confirmée : cette session a cessé de produire des messages.
Après rechargement de la fenêtre VS Code, une nouvelle simulation s'est
connectée au broker redémarré et une mesure a été reçue. Le code de
reconnexion est conservé ; il faudra refaire le contrôle sans relancer Wokwi
avant de considérer la reprise automatique validée.
Le flux Node-RED local est disponible dans `../node-red/flows.json`.

## Alerte exacte de l'ESP32 et fermeture à distance

L'ESP32 publie maintenant une alerte sur `ma'a/site01/leak/alert` lorsque sa LED rouge s'allume. Le message reprend l'enveloppe commune (`device_id`, `module`, `timestamp`, `data`) ; `data.alert_type` vaut `NIGHT_FLOW` ou `DAY_HIGH_FLOW`, avec `data.flow_rate_l_min`. Le flux Node-RED reçoit cet événement et envoie le texte français à Telegram. Les messages de débit et d'état de vanne existants gardent leur format. La vanne fermée continue à produire une notification distincte via `ma'a/site01/leak/valve/status`.

Pour demander la fermeture depuis une future application, publier sur `ma'a/site01/leak/valve/command` un JSON ciblant `esp32-leak-01`, contenant `module: "leak_detection"` et `data: {"action":"CLOSE","command_id":"demo-close-01"}`. Utiliser un identifiant neuf pour chaque commande, QoS 1 et sans `retain`. L'ESP32 accepte déjà cette commande et répond sur `ma'a/site01/leak/valve/status`. Le bouton Wokwi « FERMER VIA APPLI » reste une simulation locale ; il ne représente pas encore une interface d'application réelle.

Le test MQTT local de l'alerte nocturne à 5 L/min a reçu la confirmation « Notification Telegram envoyée ». Pour vérifier la chaîne complète avec Wokwi, reconstruire le programme, redémarrer la simulation, choisir NUIT, ouvrir le robinet à moins de 15 L/min et attendre 35 secondes. La LED rouge et la notification doivent apparaître, sans fermeture de la vanne.
