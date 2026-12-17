# Mémo — Broches de l'ESP32-S3-WROOM-1 (N16)

> ⚠️ Les tableaux fournis au départ (GPIO 2, 5, 12, 15, 6–11, 34–39, SENSOR_VP/VN…) concernent l'**ESP32 classique (WROOM-32)**, pas le S3. Le S3 a une autre numérotation et d'autres contraintes. Ils sont conservés en **annexe**.
> Sources : datasheets ESP32-S3 et ESP32-S3-WROOM-1 d'Espressif, de mémoire. Les points marqués [À VÉRIFIER] sont à confirmer dans la datasheet avant de router le PCB.

## 1. Broches de strapping (lues au démarrage)

| GPIO | Rôle au démarrage | Résistance interne | Risque |
|---|---|---|---|
| **GPIO0** | 0 = mode flashage, 1 = lancer le programme | Pull-up | Forcée à 0 → la carte reste en attente de flashage. Bouton BOOT + reset auto |
| **GPIO46** | Avec GPIO0 = 0, doit être à 0 pour flasher ; active aussi les messages ROM | Pull-down | Forcée à 1 → flashage impossible. À éviter |
| **GPIO45** | Tension de la flash (VDD_SPI) | Pull-down | **La plus dangereuse** : forcée à 1 → mauvaise tension de flash, plantage. Ne rien y brancher |
| **GPIO3** | Choix de la source JTAG | Flottante | Peu critique en usage normal |

Modes de démarrage :

| GPIO0 | GPIO46 | Mode |
|---|---|---|
| 1 | x | Démarrage du programme (SPI boot) |
| 0 | 0 | Flashage (download) |
| 0 | 1 | Invalide |

## 2. Broches à ne pas utiliser ou à réserver

| GPIO | Raison | Utilisable ? |
|---|---|---|
| **GPIO26 à 32** | Flash interne (et PSRAM) | **Non sorties sur le module**, rien à faire |
| **GPIO33 à 37** | Utilisées par la PSRAM octale **uniquement** sur les versions R8/R16 | Libres sur la **N16** (sans PSRAM). Seules 35, 36 et 37 sont sorties sur le module |
| **GPIO43 (TX0) / GPIO44 (RX0)** | UART0 : CH340C, programmation, console, LaserGRBL | À réserver à l'USB-série |
| **GPIO19 (D−) / GPIO20 (D+)** | USB natif (USB-série/JTAG intégré) | À réserver si l'USB natif est câblé, sinon libres |
| **GPIO39 à 42** | JTAG (MTCK, MTDO, MTDI, MTMS) | Libres si pas de débogage JTAG externe |
| **GPIO22 à 25** | N'existent pas | — |

## 3. Analogique

| ADC | GPIO | Avec Wi-Fi |
|---|---|---|
| **ADC1** | GPIO1 à 10 | **OK** → capteurs analogiques ici |
| ADC2 | GPIO11 à 20 | Conflit avec le Wi-Fi [À VÉRIFIER : selon la version d'ESP-IDF, lecture parfois possible mais non fiable] → à éviter |

## 4. Différences importantes avec l'ESP32 classique
- **Pas de broches « entrée seule »** : toutes les GPIO peuvent être en sortie et ont des pull-up/pull-down internes.
- **Pas de SENSOR_VP / SENSOR_VN** ni de DAC.
- **USB natif** sur GPIO19/20.
- La flash est sur GPIO26–32, que le module ne sort pas : **pas de piège type « GPIO6–11 »**.
- Glitch au démarrage : sur le S3, je ne connais pas d'équivalent sûr au GPIO14 du classique [À VÉRIFIER]. Dans le doute, vérifier à l'oscilloscope la broche du laser au démarrage.

## 5. Bilan : broches libres sur le module (N16, CH340C sur UART0)

- **Totalement libres :** GPIO1, 2, 4 à 18, 21, 35, 36, 37, 38, 47, 48
- **Libres sous condition :**
  - GPIO19 et 20, si l'USB natif n'est pas câblé ;
  - GPIO39 à 42, si le JTAG externe n'est pas utilisé.
- **À éviter :** GPIO0, 3, 45, 46 (strapping) et GPIO43/44 (UART0).
- **Analogique :** GPIO1 à 10 uniquement.

Remarque : sur le DevKitC-1, la LED RGB est sur GPIO48 (ou GPIO38 selon la révision) [À VÉRIFIER sur ta carte].

---

## Annexe — ESP32 classique (WROOM-32 / DevKit D0WD-V3), pour mémoire

| GPIO | Rôle au démarrage | Résistance interne | Risque |
|---|---|---|---|
| GPIO0 | 0 = flashage, 1 = programme | Pull-up | Forcée à 0 → attente de flashage |
| GPIO2 | À 0 (ou flottante) pour flasher | Pull-down | Forcée à 1 → flashage impossible |
| GPIO5 | Réglage SDIO | Pull-up | Peu critique |
| GPIO12 (MTDI) | Tension flash : 0 = 3,3 V, 1 = 1,8 V | Pull-down | La plus dangereuse : forcée à 1 → plantage |
| GPIO15 (MTDO) | Messages de démarrage | Pull-up | Peu critique |

| GPIO | Contrainte | Utilisable ? |
|---|---|---|
| 6 à 11 | Flash interne | Jamais |
| 1 (TX0), 3 (RX0) | UART0 / USB-série | À réserver |
| 34, 35, 36 (SENSOR_VP), 39 (SENSOR_VN) | Entrées seules, sans pull interne | Entrées seulement, résistance externe |
| 14 | Signal PWM bref au démarrage | Pas pour le laser |
| ADC2 (0, 2, 4, 12–15, 25–27) | ADC inutilisable avec le Wi-Fi | Numérique seulement ; l'analogique va sur l'ADC1 (32–39) |

Libres : GPIO 4, 13, 16, 17, 18, 19, 21, 22, 23, 25, 26, 27, 32, 33, plus 34, 35, 36 et 39 en entrée.
