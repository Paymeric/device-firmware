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
    sleep/                   mise en veille réelle (esp_light_sleep_start, pas encore utilisée)
  sensors/
    accelerometer/           MPU6050 (GY-521) en I2C
  ai/
    mcp/esp32_mcp.py         serveur MCP
    agents/agent.py          agent : langage naturel -> LLM -> outils MCP
  readme.md
  requirements.txt
.mcp.json                    configuration MCP pour Claude Code
```

`core/device` contient la logique (LED, état). Les protocoles (`http`) ne font qu'appeler ces fonctions : le comportement est le même quel que soit le protocole.

## Matériel

| Élément | Broche ESP32-C6 |
|---|---|
| LED rouge / verte / bleue (+ résistance 220 Ω) | GPIO 18 / 19 / 20, masse sur G |
| GY-521 VCC / GND | 3V3 / G |
| GY-521 SCL / SDA | GPIO 22 / GPIO 23 |

## Installation

1. Arduino IDE 2 + paquet "esp32 by Espressif Systems", carte **ESP32C6 Dev Module**.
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

