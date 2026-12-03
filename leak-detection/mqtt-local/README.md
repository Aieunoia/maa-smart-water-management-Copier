# Broker MQTT local — phases 1 à 3

Mosquitto 2.1.4 est installé sur ce PC dans `G:\Apps\Mosquitto`, hors du dépôt Git. L'installation Windows a lancé le service `mosquitto` automatiquement.

Pour vérifier le broker local, ouvrir deux terminaux PowerShell. Dans le premier :

```powershell
& 'G:\Apps\Mosquitto\mosquitto_sub.exe' -h 127.0.0.1 -p 1883 -t 'maa/phase1/test' -C 1 -W 60 -v
```

Dans le second :

```powershell
& 'G:\Apps\Mosquitto\mosquitto_pub.exe' -h 127.0.0.1 -p 1883 -t 'maa/phase1/test' -m 'bonjour'
```

Le premier terminal doit afficher `maa/phase1/test bonjour`. Ce sujet sert uniquement au test d'installation. Le service par défaut écoute sur `127.0.0.1:1883` ; cette vérification locale ne teste ni TLS ni le programme ESP32.

## Connexion sécurisée

Un second processus Mosquitto utilise `127.0.0.1:8883` avec TLS et authentification. Sa configuration réelle, les certificats, la clé privée, le fichier de mots de passe hachés et les identifiants sont dans `G:\Apps\Mosquitto\local`, **hors du dépôt Git**. Le fichier `mosquitto.conf.example` illustre cette configuration sans secret.

Le certificat du serveur accepte les noms `host.wokwi.internal` et `localhost`, ainsi que l'adresse `127.0.0.1`. Le certificat public de l'autorité locale est `G:\Apps\Mosquitto\local\ca.cert.pem`. Seul ce certificat public sera copié dans le futur fichier `include/config.h` ignoré par Git. Ne jamais copier `ca.key.pem`, `server.key.pem`, `credentials.txt` ou `passwords.txt` dans le dépôt.

Le service Windows installé par Mosquitto reste actif sur le port `1883`. **Il s'agit d'un autre broker** : les messages reçus sur `1883` n'apparaissent pas sur `8883`. Pour la suite du projet, utiliser `8883` et TLS dans MQTTX, Wokwi et Node-RED.

Le processus TLS fonctionne actuellement. Après un redémarrage du PC, le relancer dans un terminal PowerShell avec :

```powershell
& 'G:\Apps\Mosquitto\mosquitto.exe' -c 'G:\Apps\Mosquitto\local\mosquitto.conf' -v
```

Garder ce terminal ouvert pendant les essais ; `Ctrl+C` arrête ce processus. Les identifiants générés localement se trouvent dans `G:\Apps\Mosquitto\local\credentials.txt`. Garder ce fichier privé et ne pas coller son contenu dans Git ou dans une capture d'écran.

La connexion TLS et la publication authentifiée ont été vérifiées avec les outils Mosquitto. Une mauvaise paire identifiant/mot de passe et une connexion anonyme ont été refusées.

## Test avec MQTTX — phase 3

La version **MQTTX CLI 1.13.3** est installée dans `G:\Apps\MQTTX\mqttx.exe`. C'est l'outil MQTTX en terminal, sans installation de l'application graphique. Son fichier a été vérifié avec l'empreinte SHA-256 publiée pour cette version.

Dans chaque terminal PowerShell utilisé pour le test, charger les identifiants privés sans les recopier dans le dépôt :

```powershell
$cred = Get-Content 'G:\Apps\Mosquitto\local\credentials.txt'
$user = ($cred | Where-Object { $_ -like 'MQTT_USERNAME=*' }) -replace '^MQTT_USERNAME=', ''
$pass = ($cred | Where-Object { $_ -like 'MQTT_PASSWORD=*' }) -replace '^MQTT_PASSWORD=', ''
```

Dans le premier terminal, s'abonner au sujet de test :

```powershell
& 'G:\Apps\MQTTX\mqttx.exe' sub -l mqtts -h 127.0.0.1 -p 8883 --ca 'G:\Apps\Mosquitto\local\ca.cert.pem' -u $user -P $pass -V 3.1.1 -t 'maa/phase3/test'
```

Attendre le message « Subscribed ». Dans le second terminal, publier :

```powershell
& 'G:\Apps\MQTTX\mqttx.exe' pub -l mqtts -h 127.0.0.1 -p 8883 --ca 'G:\Apps\Mosquitto\local\ca.cert.pem' -u $user -P $pass -V 3.1.1 -q 1 -t 'maa/phase3/test' -m 'bonjour MQTTX'
```

Le premier terminal doit recevoir `bonjour MQTTX`. Terminer l'abonnement avec `Ctrl+C`. Utiliser `127.0.0.1` : sur ce PC, `localhost` est d'abord résolu en IPv6 (`::1`), tandis que le broker TLS écoute en IPv4.

Pendant le test, MQTTX CLI a affiché « Message published », puis `read ECONNRESET` à la fermeture de la publication. L'abonné a bien reçu le message exact. Ce message de fin de connexion reste à surveiller si un autre client rencontre le même problème ; il ne vient pas d'une absence de livraison lors de ce test.

La phase 4 a validé les mesures de l'ESP32 et la commande de fermeture avec les
sujets du projet. Voir `../wokwi/README.md` pour les résultats et la limite
restante concernant la reconnexion après redémarrage du broker.
