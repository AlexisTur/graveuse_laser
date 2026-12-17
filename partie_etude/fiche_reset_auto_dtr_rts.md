# Fiche — Reset automatique de l'ESP32 (DTR / RTS)

## 1. D'où viennent DTR et RTS ?
- Ce sont des **lignes de contrôle de modem**, héritées du port série RS-232.
- Un **modem** (MOdulateur-DÉModulateur) convertissait les données numériques en sons pour les faire passer sur une ligne téléphonique.
- Le **#** (DTR#, RTS#) signifie **actif à l'état bas** : le signal est vrai quand la broche est à 0 V.

| Broche CH340C | Sens | Rôle historique | Usage dans le projet |
|---|---|---|---|
| CTS#, DSR#, RI#, DCD# | Entrées | État du modem | **Non connectées** (pull-ups internes [À VÉRIFIER], sinon 10 kΩ vers VCC) |
| **DTR#** | Sortie | « Le PC est prêt » | **Reset automatique** |
| **RTS#** | Sortie | « Le PC veut envoyer » | **Reset automatique** |

## 2. Esptool
- C'est l'outil officiel d'Espressif pour **flasher les ESP par le port série** (Python, open source).
- Il est **inclus** dans ESP-IDF, dans l'IDE Arduino (paquet esp32) et dans PlatformIO. Pour l'utiliser seul : `py -m pip install esptool`.
- Il dialogue avec le **bootloader en ROM** (gravé en usine) et pilote DTR et RTS pour mettre l'ESP en mode flashage.

## 3. Schéma (identique à l'ESP32-DevKitC)

```
   Q1 : commande EN (reset)               Q2 : commande GPIO0 (BOOT)

            3,3 V                                  3,3 V
              │                                      │
            10 kΩ                                  10 kΩ
              │                                      │
   EN ◄───────●── 1 µF ── GND           GPIO0 ◄──────●
              │                                      │
              C                                      C
   DTR# ─10kΩ─B  Q1                     RTS# ─10kΩ─B  Q2
              E                                      E
              │                                      │
   RTS# ──────┘                          DTR# ───────┘
```

Lecture : sur chaque transistor, le signal **à l'émetteur** est celui qui « commande » la sortie (RTS# → EN, DTR# → GPIO0). Le signal sur la base ne fait qu'autoriser l'action.

| Transistor | Base (via 10 kΩ) | Émetteur | Collecteur |
|---|---|---|---|
| Q1 | DTR# | RTS# | EN |
| Q2 | RTS# | DTR# | GPIO0 |

**Composants :**
- 2 NPN : MMBT3904 ou S8050 (SOT-23), ou un UMH3N double ;
- 2 résistances de base de 10 kΩ ;
- pull-ups de 10 kΩ sur EN et sur GPIO0 ;
- **1 µF** entre EN et GND ;
- bouton **RESET** entre EN et GND, bouton **BOOT** entre GPIO0 et GND : **à garder**, comme plan B.

**Liaison série (croisée) :** CH340C TXD → RX de l'ESP, CH340C RXD ← TX de l'ESP. Résistances série de 470 Ω à 1 kΩ en option.

| | RX de l'ESP | TX de l'ESP |
|---|---|---|
| ESP32-S3 (UART0) | GPIO44 | GPIO43 |
| ESP32 classique | GPIO3 | GPIO1 |

## 4. Table de vérité (niveaux des broches)

| DTR | RTS | EN | GPIO0 | Signification |
|---|---|---|---|---|
| 1 | 1 | 1 | 1 | Neutre |
| 0 | 0 | 1 | 1 | Neutre (**terminal série qui ouvre le port**) |
| 1 | 0 | **0** | 1 | ESP maintenu en reset |
| 0 | 1 | 1 | **0** | GPIO0 tirée à 0 (BOOT) |

## 5. Séquence d'esptool
1. DTR = 1, RTS = 0 : **EN = 0**, l'ESP est en reset.
2. DTR = 0, RTS = 1 : **GPIO0 = 0** tout de suite. EN remonte **lentement** grâce au filtre RC (10 kΩ × 1 µF ≈ 10 ms).
3. EN passe son seuil, l'ESP démarre et **lit GPIO0 = 0** : il entre en **mode flashage**.
4. Après le flashage, un reset simple avec GPIO0 = 1 lance le nouveau programme.

Le condensateur sur EN garantit que GPIO0 est **déjà à 0** au réveil de l'ESP. Son absence est un défaut connu de certains clones.

## 6. Pourquoi des transistors NPN ?
1. **Logique « seulement si différents »** : un terminal série ou LaserGRBL qui met DTR = RTS ne redémarre **pas** la carte.
2. **Collecteur ouvert** : les transistors ne font que tirer à 0, jamais à 1. Ils sont donc compatibles avec les pull-ups, les boutons et l'ESP, sans court-circuit possible.
3. **Isolation** : USB débranché ou CH340C éteint, les transistors sont bloqués. La carte démarre normalement sur le 12 V.

## 7. Est-ce obligatoire ?
**Non**, mais tous les DevKits l'ont.

| Option | Avantages | Inconvénients |
|---|---|---|
| Boutons seuls | Gain ≈ 0,10 € | BOOT et RESET à la main à chaque flashage |
| **CH340C + 2 NPN (retenu)** | Éprouvé, indépendant du programme | ≈ 1 € de composants |
| USB natif S3 (GPIO19 = D−, GPIO20 = D+) | Pas de CH340C, reset interne, JTAG | Port perdu si le programme plante ou réutilise GPIO19/20 ; support FluidNC [À VÉRIFIER] |

**Variante possible** pour le S3 : CH340C **et** USB natif sur le même PCB.
