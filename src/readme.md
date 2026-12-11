# device-firmware

Firmware ESP32-C6 + agent IA. Carte : ESP32-C6-DevKitC-1 (Arduino IDE, carte "ESP32C6 Dev Module").

## Structure

```
device-firmware.ino          point d'entrée Arduino (setup / loop)
src/
  config.h                   Wi-Fi, broches
  core/
    wifi/                    connexion Wi-Fi
    device/                  état de la carte (active / inactive) et LED
    http/                    serveur HTTP REST + description des services (GET /api)
    coap/                    serveur CoAP
    sleep/                   mise en veille réelle (esp_light_sleep_start, pas encore utilisée)
  sensors/
    accelerometer/           MPU6050 (GY-521) en I2C
  ai/
    mcp/esp32_mcp.py         serveur MCP
    agents/agent.py          agent : langage naturel -> LLM -> outils MCP
  bench/bench.py             mesures de performance HTTP / CoAP
  readme.md
  requirements.txt
.mcp.json                    configuration MCP pour Claude Code
```

`core/device` contient la logique (LED, état). Les protocoles (`http`, `coap`) ne font qu'appeler ces fonctions : le comportement est le même quel que soit le protocole.

## Matériel

| Élément | Broche ESP32-C6 |
|---|---|
| LED rouge / verte / bleue (+ résistance 220 Ω) | GPIO 18 / 19 / 20, masse sur G |
| GY-521 VCC / GND | 3V3 / G |
| GY-521 SCL / SDA | GPIO 22 / GPIO 23 |

## Installation

1. Arduino IDE 2 + paquet "esp32 by Espressif Systems", carte **ESP32C6 Dev Module**.
   Bibliothèques (gestionnaire de bibliothèques) : **CoAP simple library**.
2. Renseigner le Wi-Fi dans `src/config.h` (l'ESP32 ne fonctionne qu'en 2,4 GHz), téléverser, lire l'IP dans le moniteur série (115200 bauds).
3. Côté PC : `pip install -r src/requirements.txt`

## Partie 1 : LAN, HTTP, IA générative + MCP (tag `http`)

### Services REST

| Méthode | Route | Rôle |
|---|---|---|
| GET | `/api` | liste des services (méthode, chemin, description, paramètres) |
| GET | `/api/core/status` | état, uptime, IP |
| GET / POST | `/api/core/sleep` | lire l'état / passer en `inactive` (LED éteintes, capteur désactivé) |
| GET / POST | `/api/core/wakeup` | lire l'état / repasser en `active` |
| POST | `/api/led/on?name=red` | allumer une LED (toutes si pas de `name`) |
| POST | `/api/led/off?name=red` | éteindre une LED (toutes si pas de `name`) |
| GET | `/api/led/status` | état des LED |
| GET | `/api/sensors/accelerometer` | accélération (g), gyroscope (°/s), température de la puce |

Requêtes manuelles (PowerShell) :

```
curl.exe http://<IP>/api
curl.exe -X POST "http://<IP>/api/led/on?name=red"
curl.exe http://<IP>/api/sensors/accelerometer
```

### MCP : pourquoi cette solution est flexible

Les outils MCP ne sont pas écrits à la main. Chaque route est déclarée sur l'ESP32 avec `addRoute(...)`, qui l'enregistre aussi dans `GET /api` avec sa description et ses paramètres.
Au démarrage, `esp32_mcp.py` lit `GET /api` et crée un outil par service (`post_led_on`, `get_led_status`, ...).
Ajouter une route sur l'ESP32 suffit donc pour que l'IA puisse l'utiliser, sans toucher au code Python.
Deux outils génériques (`list_services`, `call_service`) restent disponibles même si la carte est injoignable au démarrage.

Le serveur MCP parle le protocole standard (stdio), il fonctionne avec n'importe quel client MCP :

- **Claude Code** : lancer `claude` à la racine du dépôt, le fichier `.mcp.json` est lu automatiquement (`/mcp` pour vérifier).
- **Notre agent** (`src/ai/agents/agent.py`) : client MCP + n'importe quel LLM compatible API OpenAI (Ollama en local, Gemini, ...).

```
# PowerShell. Ollama en local (par défaut) : ollama pull qwen2.5:3b
$env:ESP32_URL = "http://<IP>"
python src/ai/agents/agent.py

# ou un LLM distant compatible OpenAI, par exemple Gemini
$env:LLM_URL = "https://generativelanguage.googleapis.com/v1beta/openai/"
$env:LLM_KEY = "<clé>"
$env:LLM_MODEL = "<modèle>"
```

Chaîne complète : phrase en langage naturel -> LLM -> appel d'outil MCP -> requête HTTP -> ESP32.

Test sans IA : `python src/ai/mcp/esp32_mcp.py --test` (affiche les outils découverts).

### Partie 1bis : capteur

Accéléromètre MPU6050 (module GY-521) sur le bus **I2C** (adresse 0x68). Lecture directe des registres avec `Wire` :
réveil du capteur (registre 0x6B), puis lecture des 14 octets à partir de 0x3B (accélération, température, gyroscope).
Conversion : 16384 LSB/g pour l'accélération, 131 LSB/(°/s) pour le gyroscope, `T = raw/340 + 36.53` pour la température.

## Partie 2 : CoAP (tag `coap`)

CoAP reprend le modèle REST (GET/POST sur des ressources) mais sur **UDP**, avec un en-tête binaire de 4 octets.
Le serveur CoAP (`src/core/coap`, port 5683) expose les mêmes services que HTTP :

| Méthode | Ressource | Rôle |
|---|---|---|
| GET | `core/status` | état |
| POST | `core/sleep`, `core/wakeup` | veille / réveil |
| POST | `led/on`, `led/off` | charge utile = nom de la LED (`red`), vide = toutes |
| GET | `led/status` | état des LED |
| GET | `sensors/accelerometer` | accéléromètre |

Bibliothèque : "CoAP simple library" (Hirotaka Niisato). Le client CoAP de test est écrit à la main dans `src/bench/bench.py` (construction de l'en-tête, du token et des options Uri-Path).

### Méthode de comparaison

`python src/bench/bench.py http coap` envoie N requêtes identiques par protocole (lecture : état des LED, écriture : allumer la rouge) et mesure :

- la latence (médiane),
- les octets applicatifs envoyés et reçus,
- le nombre de paquets IP par requête (HTTP : ouverture TCP, requête, réponse, fermeture ≈ 9 ; CoAP : 2),
- l'énergie dépensée par l'ESP32, **estimée à partir de l'état de la carte** pendant l'échange.

Modèle d'énergie : on estime l'énergie que la **radio** de l'ESP32 dépense pour une requête, à partir du temps passé dans chaque état
(émission, réception), multiplié par le courant de cet état (datasheet ESP32-C6-WROOM-1, 3,3 V, tableau 6-4) :

```
E = V x ( I_TX x t_TX + I_RX x t_RX )
V = 3,3 V   I_TX = 316 mA (802.11g)   I_RX = 78 mA
t_TX = octets émis par l'ESP    (données + en-têtes IP/transport + 34 o Wi-Fi par trame) x 8 / 54 Mbit/s
t_RX = octets reçus par l'ESP   (idem) x 8 / 54 Mbit/s
```

Le reste du temps, l'ESP est dans le même état quel que soit le protocole (Wi-Fi connecté, veille du modem) : cette part est identique et n'entre pas dans la comparaison.

**Latence et veille Wi-Fi.** Par défaut l'ESP32 met sa radio en veille entre deux balises du point d'accès (~100 ms).
Une requête attend donc le prochain réveil : la latence mesurée (~100 à 170 ms) vient surtout de cette veille, pas du protocole.
On fait donc deux séries de mesures : veille active (`WIFI_POWER_SAVE true` dans `src/config.h`, réaliste pour un objet sur batterie) et veille coupée (`false`, radio toujours allumée), qui montre la latence propre à chaque protocole.

Limites : le nombre de paquets TCP est estimé (pas de capture réseau) et le débit Wi-Fi réel dépend du point d'accès. Le modèle sert à **comparer** les protocoles, pas à donner une valeur absolue.

### Résultats

Voir `src/bench/results.md` (généré par le script, une section par série de mesures).

Mesure réelle, 30 requêtes par cas, veille Wi-Fi active (réglage par défaut) :

| test | protocole | latence médiane (ms) | octets envoyés | octets reçus | paquets IP | octets sur le réseau | énergie radio ESP estimée (µJ) |
|---|---|---|---|---|---|---|---|
| read | http | 150.6 | 91 | 181 | 9 | 632 | 91 |
| read | coap | 165.9 | 17 | 101 | 2 | 174 | 28 |
| write | http | 104.9 | 97 | 180 | 9 | 637 | 91 |
| write | coap | 144.8 | 17 | 100 | 2 | 173 | 28 |

Conclusion :

- Transmissions : CoAP échange 2 paquets au lieu de 9 et environ 3,6 fois moins d'octets sur le réseau (174 contre 632). HTTP paie l'ouverture et la fermeture de la connexion TCP et des en-têtes en texte ; CoAP n'a qu'un en-tête binaire de 4 octets sur UDP.
- Énergie : l'énergie radio estimée de l'ESP est environ 3,2 fois plus faible avec CoAP (28 µJ contre 91 µJ par requête), car la radio émet et reçoit moins longtemps.
- Latence : les deux protocoles sont autour de 100 à 165 ms. Ce délai vient de la veille Wi-Fi de l'ESP32 (la radio ne se réveille qu'aux balises du point d'accès), pas du protocole : la différence HTTP / CoAP est noyée dans ce délai.
- CoAP est donc plus adapté à un objet contraint sur batterie : moins de données, moins de paquets, moins d'énergie, pour le même service REST.

