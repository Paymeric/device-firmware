# device-firmware

Projet IoT : une carte ESP32-C6 (ESP32-C6-DevKitC-1) qui propose des services sur le réseau en HTTP, CoAP et MQTT, avec un agent IA qui peut la piloter en langage naturel grâce à MCP.

## Organisation du code

```
device-firmware.ino          setup() et loop()
src/
  config.h                   Wi-Fi, broches, broker MQTT
  core/
    wifi/                    connexion au Wi-Fi
    device/                  état de la carte (active / inactive) et gestion des LED
    http/                    serveur HTTP + GET /api qui liste les services
    coap/                    serveur CoAP
    mqtt/                    client MQTT
    sleep/                   vraie mise en veille (fournie, pas encore utilisée)
  sensors/
    accelerometer/           MPU6050 (module GY-521) en I2C
  ai/
    mcp/esp32_mcp.py         serveur MCP
    agents/agent.py          petit agent : phrase -> LLM -> outils MCP
  bench/bench.py             script de mesure HTTP / CoAP / MQTT
  readme.md
  requirements.txt
.mcp.json                    config MCP pour Claude Code
```

On a mis la logique (allumer une LED, passer en veille...) dans `core/device`. HTTP, CoAP et MQTT appellent juste ces fonctions, comme ça la carte réagit pareil peu importe le protocole utilisé.

## Montage

| Composant | Broche de l'ESP32-C6 |
|---|---|
| LED rouge / verte / bleue, chacune avec une résistance de 220 Ω | GPIO 18 / 19 / 20, masse sur G |
| GY-521 VCC / GND | 3V3 / G |
| GY-521 SCL / SDA | GPIO 22 / GPIO 23 |

## Installation

1. Arduino IDE 2 avec le paquet "esp32 by Espressif Systems", carte "ESP32C6 Dev Module". Bibliothèques à installer : CoAP simple library et PubSubClient.
2. Mettre le Wi-Fi dans `src/config.h` (attention, l'ESP32 ne marche qu'en 2,4 GHz, on a utilisé un partage de connexion), téléverser, puis récupérer l'IP dans le moniteur série (115200 bauds).
3. Sur le PC : `pip install -r src/requirements.txt`

Problèmes rencontrés au début : il a fallu installer le pilote CP210x pour que Windows voie la carte, et choisir "ESP32C6 Dev Module" et pas "ESP32 Dev Module" (erreur "Wrong chip" sinon).

## Partie 1 : HTTP et IA générative avec MCP (tag `http`)

### Les services REST

| Méthode | Route | Ce que ça fait |
|---|---|---|
| GET | `/api` | liste tous les services avec leur description |
| GET | `/api/core/status` | état, temps depuis le démarrage, IP |
| GET / POST | `/api/core/sleep` | lire l'état / mettre en veille (LED éteintes, capteur bloqué) |
| GET / POST | `/api/core/wakeup` | lire l'état / réveiller |
| POST | `/api/led/on?name=red` | allumer une LED (toutes si on ne met pas de nom) |
| POST | `/api/led/off?name=red` | éteindre une LED (toutes si on ne met pas de nom) |
| GET | `/api/led/status` | état des LED |
| GET | `/api/sensors/accelerometer` | accélération (g), gyroscope (°/s), température de la puce |

Exemples de requêtes à la main dans PowerShell :

```
curl.exe http://<IP>/api
curl.exe -X POST "http://<IP>/api/led/on?name=red"
curl.exe http://<IP>/api/led/status
```

### Le serveur MCP

Le prof voulait une solution MCP la plus flexible possible, et pas des outils écrits à la main. Notre idée : c'est la carte qui décrit elle-même ses services.

Sur l'ESP32, chaque route est ajoutée avec `addRoute(...)`. Cette fonction déclare la route ET l'ajoute à la liste renvoyée par `GET /api` (méthode, chemin, description, paramètres).
Quand le serveur MCP (`esp32_mcp.py`) démarre, il lit `GET /api` et crée automatiquement un outil pour chaque service (`post_led_on`, `get_led_status`...).
Du coup, si on ajoute une route sur la carte, l'IA peut s'en servir directement, sans modifier le Python.
On a aussi gardé deux outils "génériques" (`list_services` et `call_service`) au cas où la carte n'est pas joignable au lancement.

Le serveur MCP utilise le protocole standard, donc il marche avec n'importe quel client MCP :

- Claude Code (c'est ce qu'on a utilisé pour la démo) : on lance `claude` à la racine du projet, il lit `.mcp.json` tout seul. On lui demande par exemple "allume la LED rouge" et il appelle l'outil `post_led_on`.
- Notre agent (`src/ai/agents/agent.py`), pour ne pas dépendre d'un client en particulier : il se connecte au serveur MCP et à un LLM compatible avec l'API OpenAI (Ollama en local, Gemini...).

```
$env:ESP32_URL = "http://<IP>"
python src/ai/agents/agent.py
```

Le trajet d'une demande : phrase -> LLM -> outil MCP -> requête HTTP -> ESP32 -> LED.

Au début on a essayé avec l'application Claude Desktop, mais elle ne chargeait pas notre serveur MCP local, c'est pour ça qu'on est passés par Claude Code.

Pour tester le serveur MCP sans IA : `python src/ai/mcp/esp32_mcp.py --test`

### Partie 1bis : le capteur

On a choisi l'accéléromètre MPU6050 (module GY-521 du kit), qui communique en I2C (adresse 0x68). On lit directement ses registres avec la bibliothèque `Wire` :
on le réveille en écrivant 0 dans le registre 0x6B, puis on lit 14 octets à partir du registre 0x3B (accélération x/y/z, température, gyroscope x/y/z).
Conversions de la datasheet : 16384 = 1 g pour l'accélération, 131 = 1 °/s pour le gyroscope, et `T = valeur / 340 + 36.53` pour la température.

## Partie 2 : CoAP (tag `coap`)

CoAP fonctionne comme du REST (GET, POST sur des ressources) mais sur UDP, avec un en-tête de seulement 4 octets. On a ajouté un serveur CoAP (port 5683) qui propose les mêmes services que le serveur HTTP :

| Méthode | Ressource | Ce que ça fait |
|---|---|---|
| GET | `core/status` | état |
| POST | `core/sleep`, `core/wakeup` | veille / réveil |
| POST | `led/on`, `led/off` | le nom de la LED est envoyé dans le message (`red`), vide = toutes |
| GET | `led/status` | état des LED |
| GET | `sensors/accelerometer` | accéléromètre |

Côté carte on utilise la bibliothèque "CoAP simple library". Côté PC, on a écrit le client CoAP nous-mêmes dans `src/bench/bench.py` (en-tête, token, options Uri-Path), pour bien voir ce qui passe dans un message CoAP.

### Comment on a comparé

Le script `src/bench/bench.py` envoie 30 fois la même requête avec chaque protocole. On a deux cas : une lecture (état des LED) et une écriture (allumer la LED rouge). Pour chaque cas on regarde :

- la latence (on garde la médiane),
- le nombre d'octets envoyés et reçus,
- le nombre de paquets IP (HTTP : ouverture de la connexion TCP, requête, réponse, fermeture, environ 9 paquets ; CoAP : 2),
- une estimation de l'énergie dépensée par la radio de l'ESP32.

Pour l'énergie, on part de l'état de la carte : quand elle émet, elle consomme le courant d'émission, et quand elle reçoit, le courant de réception (valeurs de la datasheet de l'ESP32-C6-WROOM-1 à 3,3 V). On multiplie chaque courant par le temps passé dans cet état :

```
E = V x ( I_TX x t_TX + I_RX x t_RX )
V = 3,3 V   I_TX = 316 mA   I_RX = 78 mA
t_TX = (octets envoyés par l'ESP + en-têtes) x 8 / 54 Mbit/s
t_RX = (octets reçus par l'ESP + en-têtes) x 8 / 54 Mbit/s
```

Pour les en-têtes on compte 40 octets par paquet en TCP, 28 en UDP, plus 34 octets ajoutés par le Wi-Fi.
Le reste du temps, la carte est dans le même état quel que soit le protocole, donc on ne le compte pas.

Au début, on calculait l'énergie avec la latence, et CoAP sortait plus gourmand que HTTP, ce qui n'avait pas de sens. En cherchant, on a vu que la latence venait surtout de la veille Wi-Fi de l'ESP32 : par défaut la radio dort et se réveille à chaque balise du point d'accès (environ toutes les 100 ms). Une requête doit donc attendre le réveil de la carte, et ça cache la différence entre les protocoles. On a donc gardé seulement le temps d'émission et de réception.
On peut couper cette veille avec `WIFI_POWER_SAVE false` dans `src/config.h` (radio toujours allumée), mais nos mesures sont faites avec la veille, qui est le réglage normal pour un objet sur batterie.

Limites : le nombre de paquets TCP est estimé (on n'a pas fait de capture réseau) et le vrai débit Wi-Fi dépend du point d'accès. Les valeurs servent surtout à comparer les protocoles entre eux.

### Résultats

Les résultats bruts sont dans `src/bench/results.md`.

30 requêtes par cas, veille Wi-Fi activée :

| test | protocole | latence médiane (ms) | octets envoyés | octets reçus | paquets IP | octets sur le réseau | énergie radio ESP estimée (µJ) |
|---|---|---|---|---|---|---|---|
| read | http | 150.6 | 91 | 181 | 9 | 632 | 91 |
| read | coap | 165.9 | 17 | 101 | 2 | 174 | 28 |
| write | http | 104.9 | 97 | 180 | 9 | 637 | 91 |
| write | coap | 144.8 | 17 | 100 | 2 | 173 | 28 |

Ce qu'on en retient :

- CoAP envoie 2 paquets au lieu de 9, et environ 3,6 fois moins d'octets (174 contre 632). Avec HTTP il faut ouvrir et fermer une connexion TCP à chaque fois, et les en-têtes sont en texte. CoAP envoie juste un datagramme UDP avec un petit en-tête binaire.
- Du coup la radio travaille moins longtemps : on estime 28 µJ par requête en CoAP contre 91 µJ en HTTP, soit environ 3 fois moins.
- Pour la latence, les deux sont entre 100 et 170 ms, à cause de la veille Wi-Fi expliquée plus haut. On ne voit donc pas vraiment de différence dans cette série.
- Pour un objet sur batterie, CoAP est plus intéressant : on a le même service REST mais avec moins de données et moins d'énergie.

## Partie 3 : MQTT (tag `mqtt`)

Avec MQTT les rôles sont inversés : l'ESP32 n'est plus un serveur. Elle se connecte à un broker et publie ses données dessus, et les clients s'abonnent au broker pour les recevoir.

| Topic | Sens | Contenu |
|---|---|---|
| `llmthings/aymeric/status` | ESP vers broker (retenu) | `{"status":"active"}` |
| `llmthings/aymeric/leds` | ESP vers broker (retenu) | état des LED |
| `llmthings/aymeric/accelerometer` | ESP vers broker, toutes les 5 s | mesures du capteur |
| `llmthings/aymeric/cmd` | client vers ESP | `sleep`, `wakeup`, `led on red`, `led off` |
| `llmthings/aymeric/error` | ESP vers broker | erreur sur une commande |

Dès que l'état change (que ce soit via HTTP, CoAP ou MQTT), l'ESP republie `status` et `leds`.

Broker utilisé : `broker.hivemq.com` (public, modifiable dans `src/config.h`). On avait commencé avec `test.mosquitto.org`, mais la carte n'arrivait pas à s'y connecter (erreur -4 de PubSubClient, le broker ne répondait pas à temps), alors on a changé. Bibliothèque côté carte : PubSubClient.

Pour tester avec mosquitto :

```
mosquitto_sub -h broker.hivemq.com -t "llmthings/aymeric/#" -v
mosquitto_pub -h broker.hivemq.com -t llmthings/aymeric/cmd -m "led on red"
```

### Mesures

Le même script mesure MQTT (`$env:MQTT_BROKER = "broker.hivemq.com"` puis `python src/bench/bench.py`) : il publie une commande sur `cmd` et attend la réponse de la carte sur `leds`. Il écoute aussi pendant 30 s les messages que la carte publie toute seule sur `accelerometer`.

30 requêtes par cas, veille Wi-Fi activée :

| test | protocole | latence médiane (ms) | octets envoyés | octets reçus | paquets IP | octets sur le réseau | énergie radio ESP estimée (µJ) |
|---|---|---|---|---|---|---|---|
| read | http | 140.2 | 91 | 181 | 9 | 632 | 91 |
| read | coap | 153.2 | 17 | 101 | 2 | 174 | 28 |
| read | mqtt | 166.4 | 29 | 164 | 5 | 393 | 66 |
| write | http | 25.2 | 97 | 180 | 9 | 637 | 91 |
| write | coap | 9.7 | 17 | 100 | 2 | 173 | 28 |
| write | mqtt | 154.8 | 35 | 163 | 5 | 398 | 66 |

Ce qu'on en retient :

- MQTT est entre les deux : 5 paquets et environ 395 octets par échange. La connexion TCP reste ouverte, donc pas besoin de la rouvrir à chaque fois comme en HTTP, mais il y a quand même les en-têtes TCP, et la carte répond avec deux messages (`status` et `leds`).
- Énergie radio estimée : 28 µJ en CoAP, 66 µJ en MQTT, 91 µJ en HTTP.
- La latence MQTT (environ 150-170 ms) n'est pas vraiment comparable : le message passe par le broker sur Internet, à l'aller et au retour, alors qu'en HTTP et CoAP tout reste sur le réseau local.
- Dans cette série, pour les écritures, la radio de la carte était déjà réveillée, donc la veille Wi-Fi ne gênait plus. On voit alors la vraie différence : 9,7 ms en CoAP contre 25,2 ms en HTTP.
- L'intérêt de MQTT, c'est surtout pour envoyer des données régulièrement : le client n'a rien à demander, la carte publie un message par mesure, et tous les abonnés le reçoivent. Le seul coût fixe, c'est de garder la connexion ouverte (un petit message `PINGREQ` de temps en temps).

### Bilan

| | HTTP | CoAP | MQTT |
|---|---|---|---|
| Transport | TCP, une connexion par requête | UDP | TCP, connexion gardée ouverte |
| Paquets par échange | 9 | 2 | 5 |
| Énergie radio estimée | 91 µJ | 28 µJ | 66 µJ |
| Quand l'utiliser | simple et compris partout (navigateur, curl, IA avec MCP) | le plus léger, bien pour un objet sur batterie | quand plusieurs clients veulent recevoir des données envoyées régulièrement |
