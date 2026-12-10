# Cahier des charges — Graveuse laser connectée (V0.6, brouillon de travail)

> Statut : **V0.6 à débattre**. **[À DÉCIDER]** = réponse de l'équipe attendue ; **[À VÉRIFIER]** = hypothèse technique à confirmer (datasheet, schéma, essai).
> Contexte : projet de synthèse « Objets connectés » ESEO (T. Bouvier / R. Perdriau).
>
> Historique :
> - V0 : première proposition.
> - V0.1 : caméra = ESP32-CAM existant (surveillance seule) ; laser 5 W optique pour découpe de contreplaqué ; stratégie « PCB final + firmware de démonstration » ; ajout des données du manuel MKS DLC32 V2.
> - V0.2 : électronique conçue librement (DLC32 = simple référence) ; c'est le firmware open source qu'on adapte (fichier machine + code personnalisé Grbl_Esp32) ; liste des 7 contraintes de compatibilité. Caméra : page unique servie par l'ESP principal, Wi-Fi en mode client. Capteur de flamme IR.
> - V0.3 (2026-11-24), revue après le synoptique :
>   - **caisson fermé** avec verrouillage du capot ;
>   - **plus d'écran tactile** (connecteur d'extension en bonus) ;
>   - **buzzer sur connecteur JST** à la place de l'ampli et du haut-parleur ;
>   - **chaîne de sécurité entièrement matérielle**, en partant du principe que le logiciel est défaillant ;
>   - extraction par **ventilateur 12 V** sur une sortie AUX1 (usage en garage) ;
>   - **caisson transparent filtrant** (acrylique orange) souhaité, à concilier avec le **budget plafonné à 200 €** ;
>   - **air assist reporté** après la phase 1.
> - V0.4 (2026-11-30) : **µC = ESP32-S3-WROOM-1-N16** à la place du WROOM-32E. Conséquences : phase 2 avec **FluidNC 4.x uniquement** (Grbl_Esp32 ne gère pas le S3), ~33 GPIO utilisables, bilan GPIO fait (§4.5 : 29 GPIO directs + expandeur PCA9535 pour le lent), USB-série par **CH340C sur l'UART0** + reset automatique ; achat du DevKit S3 reporté (le module N16 va directement sur le PCB). Alimentation confirmée : **12 V / 15 A** (Chengliang P180W12V). **INA226 retiré** (plus de mesure de consommation embarquée : exigence F11 supprimée).
> - V0.5 (2026-12-08) : **drivers A4988** récupérés sur la GT2560 au lieu des TMC2209 (plus d'UART drivers) ; **STEP/DIR via un 74HC595 piloté en I2S** par FluidNC (`I2SO`, moteur S3 « dedicated GPIO ») ; **PCA9535 retiré** (les GPIO libérées suffisent) ; **sortie AUX2 / électrovanne supprimée** ; schéma CH340C corrigé (CH340C en 3,3 V, pull-ups d'EN et IO0 sur le 3,3 V principal). Bilan GPIO refait (§4.5) : 3 GPIO libres (8, 19, 20). Schéma du 2026-12-08 revu : buzzer actif sur QH du 595, FLAMME_DO2 sur GPIO8.
> - V0.6 (2026-12-10) : **interface web détaillée** en 3 pages (§3.1) :
>   - page principale : vidéo, croix directionnelle (pas de 1 et 10), ventilateur, états Wi-Fi / machine / fins de course, alerte incendie (buzzer + son sur la page) ;
>   - page fichiers : fichiers disponibles pour la gravure ;
>   - page journal : terminal de l'état de la machine.
>
>   Nouvelles exigences F19 à F27. **Firmware modulaire : un module par fonction** (§2.3.1). Retour du prototype caméra (§2.1).

---

## 1. Contexte et objectifs

### 1.1 Objectif produit (long terme)
Graveuse/découpeuse laser à diode, construite sur la mécanique d'une imprimante 3D récupérée et placée dans un **caisson fermé**. Elle est pilotée par une **carte conçue par l'équipe**, fonctionnellement inspirée de la **MKS DLC32 V2** (machine de référence : vidéo YouTube = DLC32 + écran TS35 + TMC2209 + laser 5 W + pompe d'aquarium + éclairage). Elle est contrôlable :
- à distance, depuis un téléphone (Wi-Fi), avec une caméra de surveillance ;
- en local, par une interface minimale : arrêt d'urgence, bouton de réarmement, LEDs d'état, buzzer ;
- à terme, depuis **LaserGRBL**.

### 1.2 Découpage en deux phases — principe directeur

| | **Phase 1 — cours (évaluée)** | **Phase 2 — après le cours** |
|---|---|---|
| Matériel | **PCB final et complet** : tout le hard de la machine, tel qu'il servira en phase 2 | Inchangé (éventuelle révision B). Ajouts externes : air assist, éventuellement extracteur et écran |
| Firmware | **Firmware de démonstration maison** : simple, modulaire, pilote chaque périphérique et tout se commande à distance. **Pas besoin d'être compatible LaserGRBL.** | Firmware open source (Grbl_Esp32 / FluidNC) + nos blocs logiciels réutilisables |
| Évaluation | PCB, code ESP32, communication sans fil, tests unitaires | — |

**Conséquence majeure** : le PCB doit être conçu dès maintenant pour la phase 2. Le brochage doit donc rester compatible avec les firmwares open source (voir §2.2), même si notre code de cours ne les utilise pas.

### 1.3 Livrables évalués (phase 1)
1. **Synoptique** validé par les encadrants (livrable intermédiaire obligatoire).
2. **Schéma électrique + PCB** (fabriqué en externe), monté et testé.
3. **Firmware ESP32 de démonstration** + **interface téléphone en Wi-Fi**.
4. **Rapport avec les résultats des tests unitaires** (obligatoire).

### 1.4 Contraintes du cours à lever tôt
| Contrainte | Situation | Action |
|---|---|---|
| Travail en trinôme « sauf exception » | Vous êtes 2 | Faire valider le binôme **[À DÉCIDER]** |
| Protocole sans fil validé par TB/RP | Wi-Fi + WebSocket | Faire valider avec l'argumentaire du §5 |
| « Solution économe en énergie » | Machine sur secteur, rail 12 V | Traitée explicitement au §6.5 |
| Laser classe 4 en salle de TP | Probablement interdit ou encadré | Mode démo sans tir laser réel (§7) |
| Budget | **200 € maximum** pour la phase 1 | Arbitrages au §9 |

---

## 2. Choix structurants

### 2.1 Architecture microcontrôleurs — **DÉCIDÉ : option C (caméra = ESP32-CAM existant)**
- **ESP32-S3-WROOM-1-N16** (16 Mo de flash, sans PSRAM) sur notre PCB = contrôleur machine (même rôle que la DLC32). **DÉCIDÉ en V0.4.** Pourquoi le S3 : ~33 GPIO utilisables (contre ~25 sur l'ESP32 classique), USB natif en secours, FluidNC le prend en charge depuis la v4.0. 16 Mo : marge confortable pour le firmware, la mise à jour par Wi-Fi (OTA, deux emplacements) et les pages web. La PSRAM est inutile (la caméra est sur l'ESP32-CAM).
- **ESP32-CAM** (déjà en stock, avec sa carte de programmation MB) = caméra de **surveillance seule**, fixée dans le caisson. Il **diffuse lui-même son flux en Wi-Fi** vers le téléphone.

Pourquoi ne pas faire transiter la vidéo par l'ESP principal en série (idée « petit IC caméra + SD → UART → ESP ») :
- Débit : un flux VGA MJPEG ≈ 2–5 Mbit/s. Un UART fiable entre deux cartes plafonne autour de 1–2 Mbit/s. → ça ne passe pas.
- Charge : l'ESP principal devrait recevoir puis réémettre la vidéo. Cela consomme son CPU, sa RAM et le Wi-Fi au détriment de la génération des pas moteurs, ce qui entraîne des défauts de gravure.
- L'ESP32-CAM sait déjà streamer en Wi-Fi (exemple officiel `CameraWebServer`). C'est la solution la plus simple et la plus robuste.

Intégration sur notre PCB (l'ESP32-CAM n'est pas soudé : il est enfiché ou relié par un câble court) :
| Liaison | Rôle |
|---|---|
| 5 V commuté par MOSFET (commandé par l'ESP principal) | **Couper la caméra quand personne ne regarde** → argument « économe en énergie » |
| UART (2 fils) ESP principal ↔ ESP32-CAM | Signalisation : identifiants Wi-Fi, adresse IP, état, LED flash |
| GND commun | — |

**Une seule page sur le téléphone — DÉCIDÉ : servie par l'ESP principal.**
La page (widgets de commande + état des capteurs + vidéo) est servie par l'ESP principal. La vidéo y est intégrée par une simple balise `<img src="http://<ip-cam>:81/stream">` : c'est **le navigateur du téléphone** qui va chercher le flux directement chez l'ESP32-CAM. Les deux ESP n'échangent jamais la vidéo entre eux. Une balise `<img>` peut afficher une image venant d'une autre adresse sans configuration particulière (pas de blocage CORS pour une image).

Pourquoi pas l'inverse (page servie par l'ESP32-CAM, qui relaierait les ordres en UART) :
- la commande de la machine dépendrait de la caméra : caméra coupée ou plantée = plus d'interface. Or on veut justement pouvoir couper la caméra pour économiser l'énergie ;
- l'ESP32-CAM est déjà le plus chargé (compression JPEG + envoi du flux) ;
- les ordres feraient un détour Wi-Fi → ESP32-CAM → UART → ESP principal : plus de latence, un point de panne de plus, et le contrôleur machine ne serait plus maître de sa propre interface.

**Retour du prototype (V0.6, décembre 2026)** : ESP32 classique en « hub » + ESP32-CAM, tous deux en client sur la box, page servie par le hub.
- **Le principe « le navigateur va chercher la vidéo directement chez la caméra » est validé** : 15 à 25 img/s en VGA avec un bon signal, et l'ESP principal n'est jamais traversé par la vidéo.
- Le prototype transporte les images par **WebSocket** (port 80, une image JPEG par message) plutôt que par MJPEG `<img src=…:81/stream>`. Avantages : plusieurs spectateurs possibles, statistiques envoyées sur le même canal, qualité adaptative pilotée par la caméra. **[À DÉCIDER : WebSocket ou MJPEG]**.
- **À éviter : faire relayer la vidéo par un ESP connecté à deux réseaux à la fois** (point d'accès pour la caméra + client sur la box). Mesuré : blocages de 0,2 à 1,3 s et coupures toutes les 15 à 20 s, car l'ESP n'a qu'une radio à partager entre les deux réseaux. Ça confirme le choix du mode client (§5).
- Le signal de la caméra compte beaucoup : à −75 dBm, le débit s'effondre. Antenne externe (connecteur IPEX, résistance 0 Ω à déplacer) ou caméra proche de la box **[À VÉRIFIER une fois dans le caisson]**.
- Le serveur web de l'ESP-IDF refuse par défaut les en-têtes HTTP de plus de 512 octets (erreur 431 sur certains navigateurs de PC) : porter `CONFIG_HTTPD_MAX_REQ_HDR_LEN` à 2048.
- Le hub trouve la caméra par son nom mDNS (`esp32-cam.local`), sans UART. Sur le PCB, l'UART reste utile pour transmettre les identifiants Wi-Fi et commander la caméra.

**Scénario d'allumage de la caméra :**
1. Le téléphone affiche la page de l'ESP principal (caméra éteinte, 0 mA).
2. L'utilisateur appuie sur « Caméra » → message WebSocket `{"cmd":"cam","on":true}`.
3. L'ESP principal ferme le MOSFET d'alimentation 5 V de l'ESP32-CAM.
4. L'ESP32-CAM démarre et se connecte au réseau Wi-Fi (voir §5), en **client**. Elle lance son serveur de flux.
5. L'ESP32-CAM envoie « prête + son adresse IP » à l'ESP principal par l'UART.
6. L'ESP principal transmet l'adresse à la page par WebSocket ; la page insère la balise `<img>`. Durée attendue : quelques secondes **[À MESURER]**.
7. Arrêt : bouton « Caméra off », fermeture de la page, ou délai d'inactivité → l'ESP principal coupe le MOSFET.

Rôle exact de l'UART (pas de vidéo dessus) : signalisation seulement. Adresse IP de la caméra, « je suis prête », état, LED flash, résolution. Avec le mode client retenu (§5), l'UART est **indispensable** : l'adresse IP de la caméra n'est pas connue d'avance, et c'est aussi par l'UART que l'ESP principal donne à la caméra le nom et le mot de passe du réseau.

Points de vigilance électriques :
- **Alimentation fantôme** : quand l'ESP32-CAM est coupée, la broche TX de l'ESP principal (au niveau haut au repos) l'alimente partiellement par ses diodes de protection internes. Il faut une résistance série (~1 kΩ) sur chaque fil UART **et** passer la broche TX en entrée quand la caméra est coupée.
- **Commutation côté +5 V** (interrupteur « high-side » : MOSFET P ou load switch), pas côté masse. Couper la masse d'une carte reliée par l'UART ferait circuler le courant de retour par les fils de données.
- Pics de courant de l'ESP32-CAM au démarrage du Wi-Fi : condensateur local de quelques centaines de µF côté caméra **[À VÉRIFIER sur datasheet]**.
- L'ESP32-CAM a très peu de broches libres (la plupart sont prises par la caméra et la SD). Il faut identifier les 2 broches de l'UART **[À VÉRIFIER]**. La SD de l'ESP32-CAM ne sera pas utilisée : on garde la SD de la carte principale.
- L'exemple `CameraWebServer` ne sert en pratique le flux qu'à **un seul spectateur à la fois** **[À VÉRIFIER]**. Ça suffit pour la surveillance depuis un téléphone.
- Dans un caisson fermé, la fumée encrasse l'objectif : prévoir un emplacement facile à nettoyer, hors du panache de fumée.

### 2.2 Conception électronique libre + firmware open source adapté — **DÉCIDÉ**
La DLC32 n'est qu'une **référence fonctionnelle**. On conçoit notre propre électronique (brochage, choix des composants, architecture) et **c'est le firmware open source qu'on adapte à notre carte**, pas l'inverse.

> **V0.4 : avec l'ESP32-S3, Grbl_Esp32 est exclu** (ESP32 classique uniquement). La phase 2 se fera avec **FluidNC 4.x**, où le brochage se décrit dans un fichier YAML. Le tableau ci-dessous (fait sur Grbl_Esp32) reste valable dans l'esprit : on adapte un fichier de configuration, pas l'électronique.

C'est possible simplement avec Grbl_Esp32 (vérifié dans le code présent dans `Grbl_Esp32-main/`) :

| Ce qu'on adapte | Où / comment | Effort |
|---|---|---|
| **Brochage** (step/dir, fins de course, laser, SD, sondes…) | Un fichier de définition machine `src/Machines/notre_carte.h` : une ligne `#define X_STEP_PIN GPIO_NUM_xx` par signal (voir `mpcnc_laser_module_v1p2.h`, ~40 lignes) | Faible |
| **Pas/mm, vitesses, accélérations, courses, micro-pas** | Paramètres `$100`, `$110`, `$120`, `$130`…, modifiables **sans recompiler**, même depuis LaserGRBL. Valeurs par défaut dans le fichier machine (`DEFAULT_X_STEPS_PER_MM`…) | Nul |
| **Drivers TMC2209 en UART** (courant réglé par logiciel) | Pris en charge (`TrinamicUartDriver`, exemple `TMC2209_4x.h`) | Faible |
| **Nos LEDs, buzzer, caméra, gestion de veille, supervision sécurité** | Points d'extension prévus par Grbl_Esp32 : `machine_init()`, `user_defined_macro()`, `user_m30()`… déclarés via `CUSTOM_CODE_FILENAME` | Moyen — **c'est là que nos blocs de phase 1 viennent se brancher** |

Remarque : Grbl_Esp32 est archivé au profit de **FluidNC**, où le brochage se décrit dans un fichier YAML sans recompiler. FluidNC est moins pratique pour greffer du code personnel **[À VÉRIFIER]**. Le choix Grbl_Esp32 / FluidNC se fera en phase 2.

**Les vraies contraintes de compatibilité** (ce que le PCB doit respecter, et rien d'autre).
Niveau de preuve :
- **Grbl_Esp32** : vérifié dans le code local.
- **FluidNC** : seulement en partie (documentation communautaire et notes de version ; le wiki officiel n'était pas joignable).

On retient l'**intersection des deux**, c'est-à-dire le choix le plus prudent, qui laisse les deux firmwares possibles.
1. **µC = ESP32-S3** (WROOM-1-N16) — **choix V0.4, qui abandonne l'intersection des deux firmwares**.
   - Grbl_Esp32 : ESP32 classique uniquement → **exclu**.
   - FluidNC : ESP32-S3 pris en charge depuis la série 4.0 (première version officielle : v4.0.2-pre1 ; 4.0 annoncée stable). Version S3 récente : à valider avant le routage **[À VÉRIFIER : pas moteurs via I2SO sur S3, PWM laser]**.
2. **STEP/DIR des moteurs** sur un **74HC595 piloté en I2S** (comme la MKS DLC32) — **DÉCIDÉ en V0.5**. Pas d'expandeur I2C/SPI pour les pas (trop lent, non pris en charge).
   - FluidNC : moteurs de pas `Timed`, `RMT`, `I2S_STATIC`, `I2S_STREAM` (vérifié dans `Stepping.cpp`). Sur S3, l'I2SO a une implémentation dédiée (`esp32s3/i2s_engine_dedicated.cpp`) : BCK/DATA/WS générés par « dedicated GPIO », ~150 kHz d'impulsions d'après le code. Aucun retour d'utilisateur trouvé **[À VÉRIFIER sur banc avant routage]**.
   - Sorties notées `I2SO.n` dans le YAML ; `I2SO.n` = bit n, envoyé MSB en premier → `I2SO.0` = Q0 du 595 (déduit du code, à confirmer avec une LED par sortie).
   - FluidNC accepte en plus des **extensions d'E/S lentes** (ex. carte « Airedale » reliée en UART) **[À VÉRIFIER pour I2C/PCA95xx]**.
   - Contraintes 3 à 7 : non vérifiées pour FluidNC **[À VÉRIFIER]**.
3. **Drivers** : step/dir standard. **DÉCIDÉ en V0.5 : A4988** (récupérés sur la GT2560), micro-pas 1/16 (MS1–3 à VDD = 3,3 V, ponts à souder pour garder le choix).
4. **Laser** sur une sortie GPIO capable de PWM (toutes les sorties de l'ESP32-S3 le sont via LEDC), hors broches de strapping. Strapping du S3 : **GPIO0** (mode de démarrage), **GPIO3** (source JTAG), **GPIO45** (tension de la flash : doit être bas au démarrage, équivalent du GPIO12 de l'ESP32 classique), **GPIO46** (doit être bas pour le flashage).
5. **Carte SD sur bus SPI** (broche CS configurable).
6. **Fins de course / flamme / état de la chaîne de sécurité** sur des entrées GPIO, avec pull-up externe. Analogique (flamme AO) sur l'**ADC1 = GPIO1 à 10** : l'ADC2 est partagé avec le Wi-Fi.
7. Une **liaison USB-série sur l'UART0** (**GPIO43 = TX, GPIO44 = RX** sur le S3) pour LaserGRBL en filaire, via un **CH340C** (le port COM reste stable même si le firmware redémarre, contrairement à l'USB natif). Broches interdites : GPIO26 à 32 (flash interne). GPIO19/20 (USB natif) laissés libres sur pastilles (§4.5).

Tout le reste est **libre et à concevoir par nous** : alimentation et protections, étages de puissance, gestion des sorties lentes (LEDs, buzzer, alim caméra, sorties auxiliaires), chaîne de sécurité matérielle, connectique, placement-routage.

Libertés de conception par rapport à la DLC32 (exemples à trancher en revue de schéma) :
| Fonction | DLC32 | Nous (proposition) |
|---|---|---|
| Drivers | TMC2209 autonomes, micro-pas par DIP | **A4988 récupérés** (0 €), micro-pas figé par ponts à souder, courant réglé par Vref |
| Écran | TS35 imposé (EXP1/EXP2) | **Pas d'écran** : économie de broches et de budget. Connecteur d'extension en bonus (§4.3) |
| Son | Buzzer partagé avec l'écran | **Buzzer déporté sur connecteur JST**, remplaçable plus tard par un module ampli + haut-parleur |
| STEP/DIR et sorties lentes | Sur 74HC595 (ENABLE compris) | STEP/DIR sur **74HC595 en I2S** ; **ENABLE en GPIO direct** avec pull-up (drivers désactivés pendant l'état indéterminé du 595 au démarrage) ; diagnostics et sorties lentes en GPIO directs (bilan §4.5) |
| Sécurité | Entrée « probe » = flamme, arrêt d'urgence logiciel | **Chaîne de sécurité entièrement matérielle** (capot, arrêt d'urgence, flamme, chien de garde), indépendante du logiciel (§6.1) |
| Caméra | — | Alimentation commutée + UART vers ESP32-CAM |

Bilan GPIO et table de brochage : voir **§4.5**.

### 2.3 Stratégie firmware de cours (phase 1)
Le code est organisé en **deux couches** :
1. **Blocs pilotes (HAL)**, un par périphérique, chacun avec son programme de test :
   - moteurs, laser, LEDs, buzzer ;
   - SD ;
   - capteurs (flamme, états de la chaîne de sécurité, fins de course) ;
   - liaison avec l'ESP32-CAM ;
   - Wi-Fi.

   Ces blocs **servent aux tests unitaires exigés par le cours** et prouvent que le PCB fonctionne.
2. **Application de démonstration** :
   - interface web téléphone ;
   - supervision sécurité (information et alertes ; la protection elle-même est matérielle, §6.1) ;
   - gestion de la veille ;
   - quelques mouvements simples (jog, prise d'origine, tracé d'un carré).

   Pas d'interpréteur G-code complet.

Ce qui sera **réutilisé en phase 2** (soyons honnêtes) :
| Bloc | Réutilisé ? |
|---|---|
| Moteurs, laser, SD, Wi-Fi de base | Non : le firmware open source les gère déjà. Ils auront servi à valider le PCB. |
| Supervision sécurité (états de la chaîne, flamme analogique, alertes) | Oui, en complément |
| Gestion de veille | Oui (absent des firmwares open source) |
| Pilotage caméra, LEDs, buzzer | Oui |
| Interface web téléphone (page + caméra) | Oui, en partie (adaptable à l'API du firmware open source) |

Règle de conception pour que ce soit vrai : **l'interface web (et un éventuel écran futur) ne parle jamais directement aux moteurs ou au laser**. Elle passe par une interface « contrôleur machine » (ex. `machine_jog()`, `machine_get_state()`). En phase 1, cette interface est notre code de démo ; en phase 2, elle appelle Grbl.

Ce que vous écrivez vous-mêmes reste largement suffisant pour être évalué sur le code. Utiliser des bibliothèques (FATFS, serveur web) reste votre code applicatif. Le cours a d'ailleurs comme objectif explicite de « s'approprier et réutiliser du code existant ».

Framework : **Arduino-ESP32 sous PlatformIO** (même environnement que Grbl_Esp32/FluidNC, donc fusion plus facile en phase 2). Il donne aussi accès aux fonctions FreeRTOS et ESP-IDF. **[À DÉCIDER : faire valider par les encadrants, la présentation cite ESP-IDF]**.
> V0.6 : le prototype caméra (hub + ESP32-CAM) est écrit en **ESP-IDF 5.3**. Dans ESP-IDF, chaque module devient naturellement un « composant » (un dossier avec son `CMakeLists.txt`), ce qui colle à l'architecture du §2.3.1.

#### 2.3.1 Architecture modulaire — un module par fonction — **DÉCIDÉ (V0.6)**

Principe : **chaque fonction de la machine est un module indépendant**. Un module, c'est :
- un fichier d'interface `nom.h` : les seules fonctions visibles des autres modules ;
- un fichier `nom.c` : le code, avec ses variables internes (`static`), invisibles de l'extérieur ;
- un **programme de test** (`test/test_nom.c`), qui sert de test unitaire pour le rapport (§7) ;
- une fonction `nom_init()` appelée au démarrage, qui renvoie une erreur si le matériel ne répond pas.

**Liste des modules**

| Couche | Module | Rôle | Matériel | Exigences |
|---|---|---|---|---|
| Pilotes | `moteurs` | Pas STEP/DIR (I2S + 74HC595), ENABLE, déplacements relatifs, prise d'origine | GPIO15–17, 21 | F1, F2, F19 |
| Pilotes | `fins_course` | Lecture filtrée (anti-rebond) de X/Y/Z_MIN | GPIO4–6 | F2, F24 |
| Pilotes | `laser` | PWM 0–100 %, ≤ 5 kHz, éteint par défaut | GPIO38 | F3 |
| Pilotes | `ventilateur` | AUX1 allumé/éteint (PWM possible) | GPIO46 | F4, F20 |
| Pilotes | `eclairage` | LED de tête / caisson, gradation | GPIO45 | F5 |
| Pilotes | `buzzer` | Bips et motifs d'alarme (incendie, sécurité, fin de travail) | QH du 595 | F17, F23 |
| Pilotes | `leds_etat` | LEDs Wi-Fi, activité, défaut | GPIO9, 47, 48 | F6 |
| Pilotes | `flamme` | Lecture analogique (ADC1) + numérique des 2 capteurs, détection | GPIO1, 2, 8, 37 | F23 |
| Pilotes | `securite` | Lecture de la chaîne (boucles, bascule, puissance laser, réarmement), diagnostics, **battement du chien de garde** | GPIO7, 14, 18, 35, 36 | F12 |
| Pilotes | `carte_sd` | Montage FAT32, lecture/écriture, liste des fichiers | GPIO10–13 | F7, F25 |
| Pilotes | `camera` | Alimentation de l'ESP32-CAM, UART (identifiants Wi-Fi, adresse IP) | GPIO39–41 | F9, F10 |
| Réseau | `wifi` | Connexion client, point d'accès de configuration, mDNS, état et signal | — | F8, F21 |
| Réseau | `serveur_web` | Pages (HTML intégré au firmware), WebSocket, décodage des commandes JSON | — | F8, F19–F26 |
| Application | `etat_machine` | **État de fonctionnement unique** (§3.1), règles de passage d'un état à l'autre, interface « contrôleur machine » (`machine_jog()`, `machine_get_state()`…) | — | F22 |
| Application | `journal` | Lignes horodatées, tampon des 200 dernières, diffusion vers la page journal, écriture sur la SD | — | F26 |
| Application | `veille` | Coupure des drivers, de la caméra et de l'éclairage après inactivité | — | F13 |
| — | `main` | Initialise les modules dans l'ordre et lance les tâches. Ne contient aucune logique | — | — |

**Règles entre modules**
1. **Dépendances dans un seul sens** : application → pilotes. Un pilote ne connaît ni le Wi-Fi, ni la page web, ni les autres pilotes. Exemple : `flamme` signale « flamme détectée », c'est `etat_machine` qui décide de lancer le buzzer, de prévenir la page et d'écrire au journal.
2. **La page web ne parle qu'à `etat_machine`** (règle déjà posée plus haut) : un appui sur « X+10 » devient `machine_jog(AXE_X, +10)`, qui vérifie l'état (pas de mouvement en alarme) avant d'appeler `moteurs`.
3. **Événements** : les pilotes publient leurs changements (fin de course appuyée, flamme, chaîne déclenchée) sur la boucle d'événements d'ESP-IDF (`esp_event`) ou une file FreeRTOS. Ils n'appellent pas directement les autres modules.
4. **Tout passe par le journal** : chaque module écrit ses messages avec `journal_ecrire("module", "message")` plutôt que `printf`. La page journal et la SD reçoivent ainsi la même chose que la console série.
5. **Réglages au même endroit** : brochage et constantes dans `config_carte.h` (équivalent du fichier machine des firmwares open source, §2.2), identifiants et options dans `menuconfig`.

**Organisation des fichiers proposée**
```
firmware/
├─ main/                 main.c (initialisation seulement), config_carte.h
├─ components/
│  ├─ moteurs/           moteurs.h, moteurs.c, test/test_moteurs.c
│  ├─ fins_course/       …
│  ├─ (un dossier par module de la liste)
│  └─ serveur_web/       serveur_web.c + pages/ (principale.html, fichiers.html, journal.html)
└─ test/                 programme de test qui enchaîne les tests unitaires
```

Lien avec la phase 2 : les modules d'application (`etat_machine`, `journal`, `serveur_web`, `securite`, `veille`, `camera`, `buzzer`) sont ceux qu'on veut réutiliser avec FluidNC (§2.3, tableau « réutilisé ? »). Seul `etat_machine` devra être réécrit pour appeler FluidNC au lieu de nos pilotes moteurs et laser.

### 2.4 Mécanique — **DÉCIDÉ : Geeetech Prusa I3 Pro B** (achetée 55 €, identifiée sur photos)
- Cadre en acrylique noir, plateau MK2A sur l'axe Y, tête sur l'axe X, axe Z à **2 moteurs** sur tiges filetées M8, écran LCD 2004, carte probablement Geeetech GT2560.
- On garde : châssis, **4 moteurs NEMA17** (X, Y, Z ×2), courroies, poulies, fins de course, **alimentation Chengliang P180W12V : 12 V, 15 A, 180 W**.
- **À relever** : étiquette des moteurs (référence, courant nominal) ; drivers de la carte (modules A4988 enfichables récupérables ou soudés) **[À VÉRIFIER]**.
- Les 2 moteurs Z partagent un seul driver (branchés en parallèle, comme sur la carte d'origine) **[À VÉRIFIER : 2 × 1,0 A en parallèle dépasse ce que tient un A4988 sans radiateur → câblage en série préféré]**.
- On retire : carte mère, hotend, extrudeur, plateau chauffant (remplacé par un nid d'abeille ou une tôle, indispensable pour la découpe), écran LCD.
- Type « Prusa i3 » (plateau mobile en Y) : axe Y lourd → vitesse raster limitée. Sans gravité pour la **découpe**, qui se fait lentement. Attention : le plateau qui avance et recule impose un caisson plus profond (course Y × 2 environ) **[À VÉRIFIER selon le modèle]**.
- **Axe Z conservé** : réglage de la focale. En découpe multi-passes, on peut descendre le focus à chaque passe (gain réel sur 3 mm).
- **Tête laser : prévoir dès maintenant la place et la fixation de la buse d'air assist** (montée en phase 2).

### 2.5 Laser — **DÉCIDÉ (très probable) : module Laser Tree LT-20W-A** (manuel `A1NZ2CI4XRL.pdf`)
Caractéristiques (manuel du fabricant) :
| Paramètre | Valeur | Conséquence pour nous |
|---|---|---|
| Puissance optique | **4 W ± 0,5 W** (« 20 W » = nom commercial) | Découpe du contreplaqué 3 mm plus lente qu'avec 5 W : plus de passes **[À VÉRIFIER par essais]** |
| Longueur d'onde | 450 nm ± 10 nm | Lunettes et acrylique filtrant à choisir pour 440–460 nm |
| Alimentation | **12 V, 1,6 A** (≈ 19 W). Le 24 V n'est **pas** pris en charge (« nous contacter ») | **Alimenté directement par le 12 V de l'imprimante** (pas de convertisseur), via l'interrupteur de puissance de la voie 1 |
| Commande | PWM **0 / 3–12 V**, **0–5 kHz** ; « prise en charge de la modulation PWM 5 V » | Notre buffer 5 V convient (seuil haut ≥ 3 V). Une sortie 3,3 V directe de l'ESP32 serait trop juste. Fréquence limitée à **5 kHz** (1 kHz par défaut) |
| Connecteur | **XH2.54, 3 broches**, dans l'ordre physique **PWM (jaune) – GND (noir, broche du milieu) – VCC +12 V (rouge)**, sur la carte du module comme sur la photo « connexion correcte » du manuel | Câble droit : notre connecteur doit avoir le **GND au milieu** et le PWM et le +12 V sur les broches extérieures. Le fabricant met en garde contre l'inversion rouge/jaune |
| Branchement à chaud | **Non supporté** (« risque d'endommager le module ») | Ne jamais (dé)brancher le connecteur sous tension. La coupure/rétablissement du 12 V par la voie 1 de la chaîne de sécurité doit se faire avec une **montée progressive (soft-start)** et **TTL maintenu à 0** pendant la remise sous tension **[À VÉRIFIER auprès du fabricant]** |
| Focale | Réglable : ~20 mm pour la gravure, ~50 mm pour la découpe | L'axe Z (ou le réglage manuel) sert à régler la hauteur |
| Dimensions, masse | 35 × 35 × 95 mm, 146 g | Support de tête à dessiner, place pour la future buse d'air |

Sur la carte de commande du module : connecteur **LD** (sortie du driver vers la diode laser, câblé d'usine) et connecteur **FAN** (ventilateur de refroidissement du module, alimenté par le module dès que le 12 V est présent). Ce ne sont pas des sorties pour nous : ne rien y brancher.

Usage visé : gravure bois/cuir/carton + **découpe de contreplaqué ≈ 3 mm en plusieurs passes** **[À VÉRIFIER par essais]**. Sans air assist (phase 1), la découpe sera plus lente et plus carbonisée.

### 2.6 Caisson — **DÉCIDÉ : caisson fermé avec capot verrouillé, une seule face en acrylique orange filtrant**
Raison : protection des yeux et de la peau sans dépendre des lunettes ni de la vigilance de l'utilisateur.
- **Structure** : récupérée, opaque (bois ou MDF doublé de tôle à l'intérieur, cornières), **une face en acrylique orange** pour voir la machine.
- **Attention : acrylique orange, pas transparent incolore.** Un acrylique incolore laisse passer le bleu du laser presque entièrement : il ne protège de rien.
- Points critiques de la face en acrylique orange :
  - **Exiger une densité optique annoncée à 445 nm** (OD ≥ 4 idéalement). Un acrylique orange « déco » sans spécification arrête une grande partie du bleu, mais on ne sait pas combien **[À VÉRIFIER : fiche du fournisseur, ou mesure au luxmètre/photodiode avec le laser à faible puissance]**.
  - La protection vaut contre les **reflets** (diffus et spéculaires). Un **faisceau direct** prolongé chauffe et perce l'acrylique orange, justement parce qu'il absorbe le bleu. Le faisceau pointe vers le bas, donc ce cas reste exceptionnel.
  - **L'acrylique brûle bien.** Garder une **tôle métallique sous et autour de la zone de travail**, et compter sur la détection de flamme.
  - Avantage par rapport au métal : **le Wi-Fi passe** à travers l'acrylique.
  - **Coût** : une seule face en acrylique orange ≈ 15–30 € (un caisson tout acrylique coûterait ~60–120 €, hors budget) **[À VÉRIFIER : prix]**.
- **Capot équipé de 2 contacts de sécurité** (un par voie de la chaîne, §6.1) : capot ouvert = laser impossible, matériellement.
- Supports à prévoir : caméra, capteur(s) de flamme, éclairage LED, passe-câbles.
- **Fumées — ventilateur d'extraction prévu** : en caisson fermé, la fumée s'accumule (lentille, caméra, odeur à l'ouverture). Ventilateur 12 V (80–120 mm, ~5 €) sur une ouverture du caisson, gaine vers l'extérieur du garage, prise d'air du côté opposé. Commandé par la sortie **AUX1** (§2.7). Il reste alimenté lors d'un déclenchement de la chaîne de sécurité.
- Conséquence positive : avec le capot verrouillé, le **pilotage à distance** ne met plus en danger une personne qui passerait près de la machine.

### 2.7 Air assist — **REPORTÉ après la phase 1**
Rien à faire sur l'air assist en phase 1 (compresseur disponible à Noël). Ce qu'on garde pour la suite :
- Source : compresseur d'aérographe déjà disponible, **Fengda FD-186** (20–23 L/min à l'air libre, 230 V, 123 W, réservoir de 3 L, pressostat 3–4 bar, régulateur 0–4 bar avec filtre, sortie G 1/8).
- Architecture envisagée : compresseur autonome sur secteur → régulateur (~0,5–1,5 bar) → **électrovanne 2/2 NF 12 V** (pilotage manuel, plus de sortie dédiée sur la carte depuis la V0.5) → buse de la tête. On ne commute pas le 230 V sur notre PCB.
- Le réservoir est un tampon : le moteur redémarre à 3 bar et alimente la buse en continu. À tester : protection thermique sur une découpe longue ; purger la condensation du filtre.
- **Impact sur le PCB de phase 1** : sorties 12 V auxiliaires (MOSFET + diode de roue libre) sur borniers :
  - **AUX1 = ventilateur d'extraction — DÉCIDÉ** (PWM possible pour régler la vitesse) ;
  - ~~AUX2 = électrovanne d'air assist~~ : **supprimée en V0.5**. En phase 2, le compresseur sera piloté à la main : soit toujours actif quand il est branché, soit commandé par AUX1 si l'extraction peut tourner en permanence **[À DÉCIDER en phase 2]**.

---

## 3. Exigences fonctionnelles

**M** = indispensable pour l'évaluation, **S** = devrait, **C** = bonus, **W** = phase 2.

| ID | Fonction | Prio | Critère de validation |
|---|---|---|---|
| F1 | Piloter 3 axes pas-à-pas (X, Y, Z) | M | Déplacement de 100 mm mesuré, erreur < 0,2 mm |
| F2 | Prise d'origine sur fins de course X/Y/Z | M | Répétable ±0,1 mm sur 10 essais |
| F3 | Commander le laser en PWM 0–100 % (≤ 5 kHz, 1 kHz par défaut ; niveau 5 V) | M | Rapport cyclique vérifié à l'oscilloscope ; laser éteint au boot/reset |
| F4 | Sortie AUX1 : ventilateur d'extraction (PWM) (AUX2 supprimée en V0.5) | S | Commutation mesurée sous charge |
| F5 | Commander l'éclairage LED du caisson (PWM, gradation) | S | 0–100 % visible |
| F6 | Interface locale minimale : LEDs d'état (alimentations, chaîne de sécurité, Wi-Fi), buzzer, bouton de réarmement | M | Chaque état visible ou audible |
| F7 | Lire/écrire des fichiers sur micro-SD (FAT32) | M | Écriture d'un journal + lecture d'un fichier |
| F8 | **Tout piloter à distance** depuis un téléphone en Wi-Fi | M | Android + iOS, sans installation, latence de commande < 200 ms |
| F9 | Afficher la caméra de surveillance sur le téléphone, **meilleure image possible** (V0.6) | M | **≥ 3 img/s** en fonctionnement habituel ; au-dessus, la caméra monte en résolution aussi haut que le Wi-Fi le permet (jusqu'à 1600 × 1200) ; latence < 1 s. **DÉCIDÉ** (décembre 2026) |
| F10 | Allumer/éteindre la caméra à distance (économie d'énergie) | S | Conso caméra = 0 mA quand coupée |
| F11 | ~~Mesurer la consommation~~ : **retiré en V0.4** (INA226 supprimé) | — | Consommation mesurée à la main pour le rapport (§6.5) |
| F12 | **Chaîne de sécurité matérielle** : capot, arrêt d'urgence, flamme, chien de garde → laser coupé et verrouillé, indépendamment du logiciel | M (sécurité) | Coupure < 10 ms **[À MESURER]** ; aucune reprise sans réarmement physique ; réarmement refusé si le PWM est actif (§6.1, §7) |
| F13 | Mode veille économe | M (cours) | Conso en veille mesurée et documentée |
| F14 | Tracé démo (carré, cercle) depuis le téléphone | S | Tracé visible au crayon ou au laser basse puissance |
| F15 | Upload d'un fichier vers la SD depuis le téléphone | C | Fichier de 1 Mo transféré |
| F16 | Gravure de fichiers G-code / compatibilité LaserGRBL (USB + Wi-Fi) | W | Image gravée depuis LaserGRBL |
| F17 | Alarmes sonores (flamme, arrêt d'urgence, fin de travail) sur buzzer déporté par connecteur JST | S | Buzzer audible, remplaçable par un module ampli sans modifier la carte |
| F18 | Connecteur d'extension pour un futur écran à contrôleur intégré | C | Présent seulement s'il reste des broches après le bilan GPIO |
| F19 | **Croix directionnelle** sur la page principale : X+, X−, Y+, Y−, Z+, Z−, avec un pas de **1** ou **10** (mm) au choix | M | Chaque bouton déplace l'axe du pas choisi, dans le bon sens ; mouvement refusé (et signalé) en alarme ou au-delà d'une fin de course |
| F20 | **Bouton ventilateur** allumé/éteint (sortie AUX1) | M | L'état affiché correspond à l'état réel de la sortie, y compris après un rechargement de la page |
| F21 | **Affichage de l'état du Wi-Fi** (connecté, nom du réseau, force du signal ; mode point d'accès de configuration) | M | Changement visible sur la page en < 2 s |
| F22 | **Affichage de l'état de fonctionnement** de la machine (§3.1) | M | Chaque état provoqué en test s'affiche en < 500 ms |
| F23 | **Alerte incendie** : buzzer de la machine + notification sonore et visuelle sur la page web | M (sécurité) | Flamme simulée (briquet) → buzzer + son et bandeau rouge sur la page en < 1 s ; l'alerte reste affichée jusqu'à acquittement |
| F24 | **Affichage des capteurs de fin de course** X, Y, Z (libre / appuyé) | M | Appui à la main sur chaque capteur → changement visible en < 500 ms |
| F25 | **Page fichiers** : liste des fichiers disponibles pour la gravure (carte SD) | M | Nom, taille et date de chaque fichier ; liste à jour après ajout d'un fichier |
| F26 | **Page journal** : terminal qui affiche l'état et les événements de la machine | M | Chaque événement (changement d'état, alerte, commande reçue, erreur) apparaît horodaté ; les 200 dernières lignes restent visibles après un rechargement |
| F27 | **Firmware modulaire : un module par fonction** (§2.3.1) | M (cours) | Chaque module a son interface (`.h`), son programme de test et peut être compilé et testé seul |

### 3.1 Interface web — 3 pages (V0.6)

Toutes les pages sont servies par l'ESP principal. Elles partagent le même bandeau : nom de la machine, **état du Wi-Fi** et **état de fonctionnement**, toujours visibles, et des boutons pour passer d'une page à l'autre. Les données arrivent en temps réel par le WebSocket (§5).

#### Page principale
| Élément | Contenu | Exigence |
|---|---|---|
| Vidéo | Flux de la caméra au format 4/3, aussi grand que l'écran le permet ; meilleure image possible à ≥ 3 img/s | F9 |
| Mise en page | **S'adapte à l'écran** : ordinateur (vidéo à gauche, commandes à droite), tablette (vidéo en haut, commandes sur 2 colonnes), téléphone (une colonne, gros boutons) | — |
| Croix directionnelle | 4 flèches X/Y + 2 boutons Z+/Z−, sélecteur de pas **1** / **10** | F19 |
| Ventilateur | Bouton allumé/éteint, qui reflète l'état réel | F20 |
| État Wi-Fi | Connecté / point d'accès de configuration / déconnecté, réseau, signal | F21 |
| État de fonctionnement | Voir la liste ci-dessous | F22 |
| Fins de course | X, Y, Z : voyant « libre » ou « appuyé » | F24 |
| Alerte incendie | Bandeau rouge plein écran + son répété + bouton « acquitter » | F23 |

**États de fonctionnement** (un seul à la fois, géré par le module `etat_machine`) :
| État | Signification |
|---|---|
| Démarrage | Initialisation des modules |
| Prêt | Au repos, chaîne de sécurité réarmée |
| En mouvement | Déplacement manuel ou prise d'origine en cours |
| En gravure | Travail en cours |
| Sécurité déclenchée | Capot, arrêt d'urgence, clé ou chien de garde : réarmement physique attendu |
| **Incendie** | Flamme détectée : alerte F23 |
| Défaut | Diagnostic incohérent (§6.1), carte SD absente, etc. |
| Veille | Mode économe (F13) |

Points d'attention :
- **Qualité de l'image — DÉCIDÉ (décembre 2026)** : la meilleure qualité possible avec un **minimum de 3 img/s**. La caméra mesure chaque seconde le débit typique (médiane des dernières images) et choisit son niveau : de 1600 × 1200 à 320 × 240, avec la compression JPEG. Elle descend sous 3,5 img/s et remonte au-dessus de 6 img/s. Les blocages Wi-Fi isolés (1 à 3 s), qui touchent toutes les résolutions, ne font pas baisser la qualité. Mesure du prototype (box à 2 m, 2,4 GHz, −57 dBm) : la caméra reste en VGA, à 5,7 img/s en moyenne ; le Wi-Fi ne permet pas plus haut. Les blocages ont été réduits en agrandissant le tampon d'envoi TCP (32 Ko) et en raccourcissant le délai de retransmission (500 ms).
- **Pas de la croix** : 1 et 10 **mm** **[À VÉRIFIER : unité]**. Le pas de 10 mm sur Z est grand par rapport à la course : prévoir peut-être 0,1 / 1 sur Z **[À DÉCIDER]**.
- **Son sur la page** : les navigateurs bloquent le son tant que l'utilisateur n'a pas touché la page. Il faut un bouton « activer le son » à l'ouverture. Le son ne sort pas si la page est en arrière-plan ou le téléphone verrouillé : **le buzzer de la machine reste l'alerte principale**, la page est un complément. Une vraie notification (même téléphone verrouillé) demanderait un service extérieur **[C : phase 2]**.
- **Le téléphone n'acquitte que l'alerte affichée**, jamais la chaîne de sécurité (réarmement physique, §6.1).

#### Page fichiers
- Liste des fichiers de la carte SD gravables (`.nc`, `.gcode`, `.gc`, plus tard images) : nom, taille, date.
- Phase 1 : affichage seul (F25). Bonus : envoi d'un fichier depuis le téléphone (F15), suppression, lancement d'une gravure (F16, phase 2).

#### Page journal (log)
- Terminal en police à chasse fixe, qui défile automatiquement : chaque ligne est horodatée et indique le module qui l'a produite, par exemple `12:04:31 [securite] capot ouvert : chaîne déclenchée`.
- Contenu : changements d'état, alertes, commandes reçues du téléphone, erreurs des modules, connexions Wi-Fi.
- Les dernières lignes (200) sont gardées en mémoire et renvoyées à l'ouverture de la page ; le journal complet est écrit sur la SD (F7).
- Bonus : filtre par module, bouton « copier », et un champ de commande (ex. `$$`) en phase 2 avec FluidNC.

---

## 4. Architecture matérielle

### 4.1 Synoptique (texte, à transformer en schéma pour le livrable)
```
12 V (alim imprimante P180W12V) ─► Fusible + anti-inversion + TVS ─┬─► Drivers moteurs ×3 (VM)
                                                           ├─► Interrupteur de puissance laser (voie 1, soft-start) ─► Connecteur laser XH 3 pts PWM/GND/+12 V
                                                           ├─► MOSFET (PWM) ─► LEDs éclairage caisson
                                                           ├─► MOSFET ─► AUX1 ventilateur d'extraction
                                                           └─► Buck 12→5 V ─┬─► LDO/Buck 3,3 V ─► ESP32, logique, chaîne de sécurité
                                                                            ├─► MOSFET ─► ESP32-CAM (5 V)
                                                                            └─► Connecteur buzzer JST (5 V)
ESP32-S3-WROOM-1-N16
  ├─ I2S (BCK/DATA/WS) → 74HC595 → STEP/DIR X,Y,Z vers 3 × A4988 ; ENABLE commun en GPIO direct
  ├─ Sorties PWM (buzzer, LED de tête, ventilateur AUX1) : GPIO directs
  ├─ GPIO directs : alim caméra, LEDs d'état, diagnostics de sécurité (§4.5)
  ├─ SPI → micro-SD  (+ connecteur d'extension écran en bonus, CS séparé)
  ├─ Entrées → fins de course X/Y/Z, flamme (AO sur ADC1 + DO), états de la chaîne de sécurité
  ├─ PWM → laser TTL (via le buffer bloqué par la chaîne), LEDs
  ├─ Sortie « battement de cœur » → chien de garde matériel
  ├─ UART → ESP32-CAM (signalisation)
  └─ USB-C → CH340C → UART0 (GPIO43/44) + reset auto (2 NPN sur DTR/RTS → EN/GPIO0), boutons BOOT et RESET, HE10 8 pts (format ESEO)
Chaîne de sécurité matérielle (§6.1) : capot ×2, arrêt d'urgence (2 contacts), clé, capteur de flamme, chien de garde
  → bascule de verrouillage → voie 1 (coupe l'alim laser) + voie 2 (bloque le TTL) ; réarmement par bouton physique
ESP32-CAM (module existant, dans le caisson) ── Wi-Fi ──► téléphone (flux MJPEG)
```

### 4.2 Données du manuel MKS DLC32 V2 (référence, pas un modèle à copier)
| Élément DLC32 | Valeur | Ce qu'on en fait |
|---|---|---|
| Alimentation | 12–24 V, 5 A max, fusible 10 A, jack DC 2,1 mm | **12 V** ; bornier à vis ou XT30 plutôt qu'un jack (un jack 5 A est juste) ; fusible dimensionné au §6.2 |
| Indicateurs | LEDs VIN, 5 V, 3,3 V | Repris et complétés (état de la chaîne, Wi-Fi) |
| USB | CH340, programmation + pilotage en ligne | Repris : **CH340C** en 3,3 V sur l'UART0 du S3, connecteur **USB-C** (LaserGRBL en filaire en phase 2) + HE10 ESEO |
| Carte TF | FAT32, .nc/.gc/.gcode | Repris |
| Reset externe | Sert d'arrêt d'urgence | **Remplacé** par une chaîne de sécurité matérielle (§6.1) |
| Drivers | Supports stepstick 8+8 broches, micro-pas par DIP M0/M1/M2, connecteur pour driver externe (TB6600/TMC2160) | Supports stepstick + **A4988**. Driver externe : **W** |
| Écran | EXP1/EXP2, compatible TS24/TS35 uniquement | **Non repris** (connecteur d'extension en bonus) |
| Laser | 3 broches V/G/TTL (0–5 V, 1–10 kHz) ; 2 broches 12–24 V PWM | 3 broches obligatoire ; 2 broches en option |
| Broche « probe » | Utilisable en détection de flamme | Flamme sur entrées dédiées (ADC + chaîne de sécurité) |
| I2C | SCL réutilisable en sortie « cooler » ; SDA sert à forcer le mode programmation | **Non repris** en V0.5 (PCA9535 retiré) ; rien n'empêche de router un I2C plus tard sur les GPIO libres |
| Buzzer | Partagé avec celui de l'écran | **Déporté sur connecteur JST** |
| Spindle CNC | Sortie 0–24 V | **Non repris** (inutile pour un laser) ; remplacé par AUX1 |

Le manuel ne contient **pas le schéma** : il faut récupérer celui publié par Makerbase sur GitHub.

### 4.3 Choix composants (proposition)
| Bloc | Choix | Justification |
|---|---|---|
| µC | **ESP32-S3-WROOM-1-N16** | Voir §2.1. Empreinte 18 × 25,5 mm, 41 pastilles (différente du WROOM-32E). Antenne en bord de carte, sans cuivre ni composant dessous |
| USB / programmation | **USB-C** (2 × 5,1 kΩ sur CC1/CC2) → protection ESD (USBLC6-2SC6) → **CH340C** (quartz intégré) **alimenté en 3,3 V** (VCC et V3 reliés) → UART0 ; reset automatique par 2 NPN (type S8050/MMBT3904, 10 kΩ en base) ; **pull-ups d'EN (10 kΩ + 1 µF) et d'IO0 (10 kΩ) sur le 3,3 V principal** (pas sur la sortie V3 du CH340C) ; VBUS vers le 5 V par diode Schottky (la carte peut être flashée sans le 12 V) | Schémas de référence : ESP32-S3-DevKitC-1 (Espressif, CP2102N) et WeAct ESP32-S3 (CH343P, même brochage logique). CH340C en 3,3 V obligatoire : en 5 V son TX enverrait 5 V sur le RX du S3, non tolérant |
| Alim 3,3 V | LDO ≥ 600 mA (type SGM2212-3.3 comme sur le DevKitC, ou AP2112K-3.3) depuis le 5 V ; 10 µF + 0,1 µF au plus près du module ; EN : 10 kΩ + 1 µF | Pics Wi-Fi du S3 ~350 mA ; recommandations Espressif |
| Drivers | Supports stepstick + **A4988** récupérés ; **VDD = 3,3 V** (VIH = 0,7 × VDD) ; ENABLE actif bas avec pull-up 10 kΩ ; 100 µF + 100 nF sur VMOT par driver ; Vref ≈ 0,6–0,7 V (Rs = 0,1 Ω, moteurs 1,0 A) | 0 € ; pris en charge par FluidNC (`stepstick`) |
| STEP/DIR | **74HC595** en 3,3 V (même rail que VDD des A4988), 100 nF contre la broche 16, /MR à VCC, /OE à GND ; 33–100 Ω en série sur BCK/DATA/WS ; placé près de l'ESP | 3 GPIO pour 8 sorties ; même principe que la DLC32 ; ~0,3 € |
| LEDs / alim caméra / AUX | MOSFET N logique (AO3400 ou équivalent) ; diode de roue libre sur AUX (charges inductives) ; MOSFET P ou load switch pour le 5 V caméra | Standard, robuste |
| Sortie laser | Buffer 5 V **74AHCT1G125** (entrée /OE commandée par la chaîne de sécurité) + pull-down en entrée **et** en sortie (pas d'étage MOSFET inverseur) | Le module attend 0–5 V ; état bas garanti au démarrage et en cas de blocage |
| Chaîne de sécurité | Bascule **74LVC1G74** (ou équivalent), petites portes logiques, chien de garde matériel (type TPS3823 ou monostable 74LVC1G123), interrupteur de puissance laser (MOSFET P + transistor de commande, ou interrupteur intégré « high-side ») **[À DÉCIDER au schéma]** | Protection indépendante du logiciel (§6.1) ; quelques euros |
| Buzzer | **Buzzer actif** (SMA-13, 5 V) sur **JST-XH 2 points**, commuté côté masse par un AO3400 (pull-down de grille), commande depuis **QH du 74HC595** (V0.5, schéma du 2026-12-08) | Bips à fréquence fixe suffisants ; économise une GPIO. Diode de roue libre si le buzzer est de type magnétique **[À VÉRIFIER]**. Plus de PWM, donc plus d'option ampli + haut-parleur sur ce connecteur |
| Connecteur d'extension écran (bonus) | Bus SPI partagé avec la SD + CS dédié + broches de commande + 3,3 V/5 V/GND, **ou** UART (écrans « intelligents » type Nextion : 4 fils seulement) **[À DÉCIDER selon les broches restantes]** | Laisse la porte ouverte à un écran sans le payer maintenant |
| Flamme | Module capteur IR de flamme LM393, **version 4 broches** (VCC, GND, DO, AO) ; la version 3 broches n'a pas de sortie analogique. ~0,50 € pièce, en commander plusieurs | AO = capteur analogique pour le cours ; DO = déclenchement matériel de la chaîne |
| Organes de sécurité | Arrêt d'urgence Ø 22 mm à accrochage, **2 contacts NF** (ex. S208-031) ; 2 micro-rupteurs ou un interrupteur de sécurité de capot ; interrupteur à clé à 2 contacts NF (recommandé) ; bouton de réarmement NO | §6.1 |
| Alimentation | Buck 12→5 V 2–3 A + régulateur 3,3 V | ESP32 + ESP32-CAM : pics Wi-Fi ~500 mA chacun |

### 4.4 Bilan électrique 12 V (estimation) **[À VÉRIFIER]**
| Charge | Puissance |
|---|---|
| Laser LT-20W-A (4 W optiques, 12 V 1,6 A) | ~19 W |
| 3 moteurs NEMA17 | ~15–25 W |
| LEDs éclairage | 5–10 W |
| Logique + 2 ESP | ~4 W |
| AUX1 ventilateur d'extraction | 2–5 W |
| **Total** | **≈ 50–75 W → 4–6 A sous 12 V** (l'alimentation P180W12V, 180 W / 15 A, suffit avec une bonne marge) |

Le compresseur d'air assist (123 W, secteur) n'est pas sur le rail 12 V.

### 4.5 Bilan GPIO — ESP32-S3-WROOM-1-N16 (V0.5) **[À VALIDER en revue de schéma]**

**Broches disponibles.** Le module sort 36 GPIO : GPIO0 à 21 et GPIO35 à 48 (GPIO26 à 32 servent à la flash interne et ne sortent pas). GPIO35 à 37 sont libres sur la N16 car elle n'a pas de PSRAM ; sur une version « R8 », elles seraient prises. On retire :
- GPIO43/44 : UART0 vers la CH340C (programmation, console, LaserGRBL en filaire) ;
- GPIO0 : bouton BOOT uniquement (s'il est tiré bas au démarrage, l'ESP passe en mode flashage).

Il reste **33 GPIO**.

**Choix V0.5.**
- **STEP/DIR des 3 axes sur un 74HC595 piloté en I2S** : 3 GPIO au lieu de 6. Sur le S3, BCK/DATA/WS passent par la matrice GPIO (« dedicated GPIO ») : n'importe quelle sortie convient, on prend GPIO15 à 17, voisines sur le module (routage court).
- **A4988** : plus d'UART drivers (GPIO37/39 libérées).
- **PCA9535 retiré** : ses 9 signaux tiennent sur les GPIO libérées ; diagnostics lus directement, sans bus I2C ni interrogation périodique.
- **AUX2 supprimée.**

Résultat (révisé le 2026-12-08 d'après le schéma) : **31 GPIO utilisés, 2 libres** (GPIO19, 20) + GPIO3 laissé libre (strapping) ; le buzzer actif passe sur QH du 595, FLAMME_DO2 prend GPIO8. Une sortie libre sur le 595 (QA).

**Table de brochage**
| GPIO | Signal | Sens | Remarque |
|---|---|---|---|
| 0 | BOOT | E | Bouton BOOT seul (strapping : doit être haut au démarrage normal) |
| 1 | FLAMME_AO1 | E analogique | ADC1_CH0 |
| 2 | FLAMME_AO2 | E analogique | ADC1_CH1 |
| 3 | *libre* | — | Strapping « source JTAG » : laissée libre (le buzzer actif est sur QH du 595) |
| 4 | X_MIN | E | Fin de course, pull-up externe 10 kΩ + filtre RC, câblage NF |
| 5 | Y_MIN | E | idem |
| 6 | Z_MIN | E | idem (supprimable si la mise au point Z reste manuelle) |
| 7 | SECU_BASCULE | E | État de la bascule de sécurité. En phase 2, c'est l'entrée « porte / arrêt d'urgence » de FluidNC : toute coupure (capot, AU, flamme, chien de garde) met FluidNC en alarme |
| 8 | FLAMME_DO2 | E | Diagnostic du 2e capteur de flamme (la coupure est matérielle) |
| 9 | LED_ETAT_1 | S | Wi-Fi |
| 10 | SD_CS | S | Broches SPI natives (FSPI) : débit maximal pour la micro-SD |
| 11 | SD_MOSI | S | idem |
| 12 | SD_SCK | S | idem |
| 13 | SD_MISO | E | idem |
| 14 | BATTEMENT | S | Vers le chien de garde matériel, basculé par le logiciel (§6.1) |
| 15 | I2SO_BCK | S | → SH_CP (broche 11) du 74HC595 |
| 16 | I2SO_DATA | S | → DS (broche 14) du 74HC595 |
| 17 | I2SO_WS | S | → ST_CP (broche 12) du 74HC595 (verrou) |
| 18 | SECU_BOUCLES | E | Boucles 1 et 2 fermées (capot, AU, clé) : affiche « prêt à réarmer » |
| 19 | *libre* | — | Ex-USB D− : pastille de test, USB natif possible plus tard |
| 20 | *libre* | — | Ex-USB D+ : idem (pull-up interne activé au démarrage par l'USB natif, à garder en tête) |
| 21 | MOT_EN | S | Commun aux 3 drivers, **actif bas** : pull-up externe 10 kΩ → moteurs désactivés pendant le démarrage et tant que le 595 n'est pas initialisé |
| 35 | LASER_ALIM_PRESENTE | E | 12 V en sortie de la voie 1, pont 33 kΩ / 10 kΩ (∥ 100 nF) → 2,79 V : détecte un interrupteur de puissance en court-circuit |
| 36 | BOUTON_REARMEMENT | E | Détecte un bouton bloqué appuyé |
| 37 | FLAMME_DO1 | E | Diagnostic seulement (la coupure est matérielle) |
| 38 | **LASER_PWM** | S (PWM) | Hors strapping, hors domaine RTC (GPIO0 à 21), qui est plus exposé aux impulsions parasites au démarrage. Passe par le buffer 74AHCT1G125 bloqué par la chaîne de sécurité |
| 39 | CAM_ALIM | S | Commande du MOSFET high-side de l'ESP32-CAM ; pull-down → caméra éteinte au démarrage |
| 40 | CAM_TX | S | UART2 vers l'ESP32-CAM, 1 kΩ en série + passage en entrée quand la caméra est éteinte (§2.1) |
| 41 | CAM_RX | E | UART2, 1 kΩ en série |
| 42 | EXT_CS | S | CS du connecteur d'extension écran (bonus F18), pull-up |
| 43 | U0TXD | S | → CH340C |
| 44 | U0RXD | E | ← CH340C |
| 45 | LED_TETE_PWM | S (PWM ≥ 20 kHz) | Strapping (tension flash) : **doit être bas au démarrage**. La pull-down de grille du MOSFET le garantit, et l'éclairage reste éteint |
| 46 | AUX1_VENTILO | S (PWM) | Strapping (doit être bas pour le flashage) : pull-down de grille, ventilateur arrêté au démarrage |
| 47 | LED_ETAT_2 | S | Activité (GPIO47/48 alimentées par VDD_SPI = 3,3 V sur la N16) |
| 48 | LED_ETAT_3 | S | Défaut |

**Sorties du 74HC595** (`I2SO.n` dans le YAML FluidNC ; `I2SO.0` = QA, déduit du code, à confirmer au banc). Même affectation que la MKS DLC32, ENABLE en moins
| Sortie | Signal | Remarque |
|---|---|---|
| QA (I2SO.0) | *libre* | Ne **pas** y mettre ENABLE (état indéterminé au démarrage) |
| QB / QC (I2SO.1 / .2) | X_STEP / X_DIR | |
| QD / QE (I2SO.3 / .4) | Y_STEP / Y_DIR | |
| QF / QG (I2SO.5 / .6) | Z_STEP / Z_DIR | Les 2 moteurs Z de la Pro B sont sur un seul driver |
| QH (I2SO.7) | CMD_BUZZER | Buzzer actif via AO3400 ; un bip bref possible au démarrage, accepté |
| Règle | — | Uniquement des signaux pour lesquels un état aléatoire au démarrage est sans conséquence (ex. LED). **Jamais** CAM_ALIM, une sortie de puissance ou quoi que ce soit de lié à la sécurité |

**Règles de démarrage** (toutes les GPIO sont en entrée haute impédance pendant le reset ; les sorties du 595 sont indéterminées ≈ 1 s, jusqu'à l'initialisation de l'I2SO) :
- chaque sortie de puissance a une **pull-down de grille** : laser, LED de tête, ventilateur et caméra restent éteints ;
- **MOT_EN** a une pull-up : drivers désactivés, donc les impulsions parasites du 595 sur STEP/DIR sont sans effet ;
- le **laser est doublement bloqué** : la bascule démarre en position « déclenchée » et le buffer a une pull-down en entrée.

Points à vérifier : impulsions parasites au démarrage par broche (tableau « power-up glitches » de la datasheet ESP32-S3) **[À VÉRIFIER]** ; GPIO47/48 en 3,3 V sur la N16 **[À VÉRIFIER datasheet du module]** ; prise en charge par FluidNC de l'entrée porte / arrêt d'urgence sur GPIO7 et fonctionnement de l'I2SO sur S3 **[À VÉRIFIER sur banc]**.


---

## 5. Communication sans fil

**Choix : Wi-Fi 2,4 GHz.**
- Nécessaire pour la vidéo, qui est hors de portée du BLE.
- Le téléphone sait le faire sans installer d'application.
- Réutilisé en phase 2 (LaserGRBL en Wi-Fi).

| Aspect | Proposition |
|---|---|
| Mode réseau | **DÉCIDÉ : mode client (STA)** : les deux ESP rejoignent un réseau existant (box ou partage de connexion du téléphone). Point d'accès (AP) seulement pour la première configuration et en secours. Détails ci-dessous. |
| Accès | `http://graveuse.local` (mDNS) **[À VÉRIFIER sur Android]** ; secours au §5, point 3 |
| Interface | **Page web servie par l'ESP32** → rien à installer, Android + iOS |
| Commandes + état temps réel | **WebSocket** (explication ci-dessous) avec messages JSON |
| Vidéo | Flux MJPEG direct depuis l'ESP32-CAM |
| Sécurité | Réseau WPA2 + mot de passe d'accès à l'interface ; AP de configuration protégé par mot de passe. **Le téléphone ne peut jamais réarmer la chaîne de sécurité** (réarmement physique uniquement, §6.1) |

**Choix du mode réseau — DÉCIDÉ : B (mode client).**

| | A. L'ESP principal crée le réseau (AP) | B. Les deux ESP rejoignent un réseau existant (STA) : box ou partage de connexion du téléphone |
|---|---|---|
| Le téléphone garde Internet | **Non** (il est connecté à un réseau sans Internet ; Android/iOS peuvent même s'en déconnecter tout seuls) | **Oui** (par la box, ou par les données mobiles en partage de connexion) |
| Marche sans box (salle de TP, atelier) | Oui | Oui avec le partage de connexion du téléphone |
| Chemin de la vidéo | Caméra → **radio de l'ESP principal** → téléphone : en Wi-Fi, tout le trafic d'un point d'accès passe par lui. La vidéo occupe la radio et le cœur 0 de l'ESP principal | Caméra → box/téléphone → téléphone : **l'ESP principal n'est pas traversé** |
| Risque sur la gravure | Faible si la génération des pas est matérielle (RMT/I2S) sur le cœur 1, mais à **mesurer** (gigue des pas avec flux actif) | Aucun |
| Adresses IP | Connues d'avance (192.168.4.x) | Inconnues → la caméra les communique par l'UART (§2.1) |
| Configuration | Aucune | Saisir le nom et le mot de passe du réseau (page de configuration) |

Raisons du choix B : le téléphone **garde son accès à Internet** pendant l'utilisation, et la vidéo ne traverse plus l'ESP principal (aucun risque sur la génération des pas).

Conséquences à traiter :
1. **Première configuration (ou réseau introuvable)** : l'ESP principal ouvre un point d'accès de configuration (« Graveuse-Setup ») avec une page de saisie du nom du réseau et du mot de passe, enregistrés en mémoire flash. Principe classique (bibliothèque type WiFiManager).
2. **L'ESP32-CAM n'est configurée nulle part** : l'ESP principal lui transmet le nom et le mot de passe du réseau **par l'UART** à chaque démarrage. Un seul point de configuration, et l'UART est pleinement justifiée.
3. **Trouver l'ESP principal depuis le téléphone** (adresse IP attribuée par la box, donc inconnue) : nom `graveuse.local` (mDNS : fonctionne sur iOS et PC, support Android variable **[À VÉRIFIER]**). Sans écran, les secours sont : la liste des appareils connectés de la box ou du partage de connexion, une application de scan réseau, la console série USB, ou une adresse réservée sur la box.
4. **Trouver la caméra** : elle envoie son adresse IP à l'ESP principal par l'UART, qui la transmet à la page (§2.1).
5. **Réseau de l'école** : un réseau d'entreprise (type eduroam, identifiant + mot de passe personnels) est difficile à utiliser depuis un ESP32, et ces réseaux isolent souvent les appareils entre eux. Le téléphone ne pourrait alors pas joindre la graveuse. **En TP et en soutenance, on utilise le partage de connexion du téléphone.** **[À VÉRIFIER : le téléphone joint bien les appareils connectés à son propre partage, Android et iOS]**
6. **Secours** : si aucun réseau connu n'est trouvé après ~20 s, retour au point d'accès de configuration. La graveuse reste toujours pilotable. Une LED d'état indique le mode Wi-Fi (connecté / point d'accès de configuration).

**Le WebSocket en bref.**
- En HTTP classique, le téléphone pose une question, l'ESP répond, et la connexion se ferme. Pour afficher la position en direct, il faudrait reposer la question 10 fois par seconde.
- Un WebSocket est une **connexion qui reste ouverte**, comme un appel téléphonique. Les deux côtés peuvent envoyer un message à tout moment :
  - téléphone → ESP : `{"cmd":"jog","axe":"X","mm":10}` ;
  - ESP → téléphone, 10 fois par seconde : `{"x":42.0,"y":10.5,"laser":0,"flamme":false,"P":31.2}`.
- Alerte flamme ou arrêt d'urgence : l'ESP **pousse** l'info immédiatement, sans attendre que le téléphone la demande.
- Messages des pages de la V0.6 (§3.1) **[proposition]** :
  - téléphone → ESP : `{"cmd":"jog","axe":"Z","pas":-1}`, `{"cmd":"ventilo","on":true}`, `{"cmd":"acquitter"}`, `{"cmd":"fichiers"}` ;
  - ESP → téléphone, à chaque changement : `{"etat":"pret","wifi":{"connecte":true,"rssi":-58},"fdc":{"x":false,"y":true,"z":false},"ventilo":true}` ;
  - alerte : `{"alerte":"incendie"}` ; journal : `{"log":"12:04:31 [securite] capot ouvert"}` ; fichiers : `{"fichiers":[{"nom":"logo.nc","taille":48213}]}`.
- C'est standard dans tous les navigateurs, disponible en bibliothèque pour ESP32, et c'est le mécanisme utilisé par l'interface web de Grbl_Esp32/FluidNC.

Alternatives écartées :
- HTTP seul avec interrogation périodique : plus simple, mais latence et trafic inutiles.
- MQTT : nécessite un serveur intermédiaire (broker), inutile pour un pilotage local. **[À DÉCIDER]** si les encadrants attendent un protocole IoT « classique ».
- Application native : trop long, sans valeur ajoutée pour le cours.

---

## 6. Exigences non fonctionnelles

### 6.1 Sécurité laser — non négociable

#### Principe — DÉCIDÉ
- **Caisson fermé + capot verrouillé** (§2.6) : c'est la protection principale des yeux et de la peau.
- **On part du principe que le logiciel est défaillant** : planté, buggé, en cours de flashage, ou firmware open source mal configuré. Toute la protection est donc **matérielle**. L'ESP32 peut **lire** l'état de la chaîne (diagnostic, alertes sur le téléphone), mais il ne peut **ni la contourner ni la réarmer**.
- Rappel : le PWM du laser est produit par un périphérique matériel (LEDC) qui **continue à tourner même si le processeur est bloqué**. Une surveillance purement logicielle ne protège donc de rien dans ce cas.

#### Architecture proposée — [À VALIDER en revue de schéma]
```
DÉCLENCHEURS (n'importe lequel suffit)                   VERROUILLAGE                SORTIES
 Capot contact 1 ─┐
 AU contact 1   ──┼─ boucle 1 (NF en série) ────────────────────────────────┐
 Clé contact 1  ──┘                                                         ├─► VOIE 1 : interrupteur de puissance laser
                                                                            │   (conduit seulement si boucle 1 fermée
 Capot contact 2 ─┐                                                         │    ET bascule « autorisé »)
 AU contact 2   ──┼─ boucle 2 (NF en série) ─┐                              │
 Clé contact 2  ──┘                          │                              │
 Flamme (DO + retard RC ~1 s) ───────────────┼──► BASCULE ── « autorisé » ──┴─► VOIE 2 : /OE du buffer TTL
 Chien de garde (battement absent) ──────────┤    (mémorise                     (bloqué → pull-down → TTL = 0)
 Mise sous tension ──────────────────────────┘     le déclenchement)

 RÉARMEMENT : bouton physique NO ── ET ── boucles 1 et 2 fermées ── ET ── PWM d'entrée = 0 ──► libère la bascule
 LECTURE PAR L'ESP32 (information seulement) : boucles, bascule, puissance laser présente, bouton de réarmement
```

Fonctionnement :
- **Déclenchement** : capot ouvert, arrêt d'urgence enfoncé, clé tournée, flamme détectée, chien de garde expiré ou mise sous tension → la bascule passe à « bloqué » et **y reste**.
- **Voie 1 — puissance** : l'alimentation du laser n'est fournie que si la boucle 1 est fermée **et** que la bascule autorise. La boucle 1 agit directement, même si la bascule était en panne.
- **Voie 2 — signal** : la bascule commande l'entrée /OE du buffer TTL. Bloqué → sortie en haute impédance → pull-down → TTL = 0, instantanément, même si les condensateurs du module laser maintiennent encore sa tension.
- **Réarmement** : uniquement par un **bouton physique**, accepté seulement si toutes les boucles sont fermées **et** si le PWM venant de l'ESP32 est à 0. Ni le téléphone ni le logiciel ne peuvent réarmer. Un ESP32 figé avec PWM actif ne peut donc pas provoquer de tir au réarmement. Déverrouiller l'arrêt d'urgence ne relance rien (EN ISO 13850).
- **Mise sous tension** : la bascule démarre en « bloqué ». Ça couvre les états parasites des broches au démarrage et au flashage de l'ESP32.
- **Chien de garde matériel** : l'ESP32 doit faire basculer une broche (« battement de cœur ») depuis sa boucle principale. Si les battements s'arrêtent plus de ~1 s **[À RÉGLER]**, la chaîne se déclenche. Le battement doit être produit **par le logiciel** (pas par un timer matériel ou le LEDC), sinon un processeur figé continuerait à battre. Ça couvre le cas « ESP32 figé avec PWM actif pendant un tir ».
- **Flamme** : la sortie numérique du capteur, retardée par un filtre RC (~1 s), déclenche la chaîne sans logiciel. Le retard évite les déclenchements sur une braise de découpe passagère **[À VALIDER par essais]**. La lecture analogique par l'ESP32 reste utile pour une alerte précoce et pour le réglage (§ capteur ci-dessous).
- **Sécurité positive** : contacts NF, un fil coupé ou un connecteur débranché = déclenchement. Perte du 5 V logique → buffer non alimenté → pull-down → TTL = 0.

Pourquoi deux voies : chaque voie couvre une panne que l'autre ne voit pas.
| Panne | Voie 1 (puissance) | Voie 2 (TTL) |
|---|---|---|
| Interrupteur de puissance en court-circuit (MOSFET claqué) | ✗ | ✓ |
| Buffer TTL claqué, sortie bloquée haute | ✓ | ✗ |
| Bascule en panne bloquée sur « autorisé » | ✓ par la boucle 1 (capot, AU, clé) | ✗ |
| Condensateurs du module laser après coupure | ✗ (retard) | ✓ (instantané) |
| ESP32 figé, PWM actif | ✓ (chien de garde → bascule) | ✓ |

Limite assumée : la flamme et le chien de garde passent par la bascule seule. Si la bascule tombe en panne bloquée sur « autorisé », seuls le capot, l'AU et la clé coupent encore (par la boucle 1). Diagnostic logiciel prévu pour le repérer (ci-dessous).

Diagnostics logiciels (information, pas protection) :
- boucle ouverte mais puissance laser toujours présente → « interrupteur de puissance en court-circuit », alerte ;
- bouton de réarmement vu appuyé en permanence → défaut ;
- état de la bascule incohérent avec les boucles → défaut ;
- toute alerte est poussée sur le téléphone et signalée au buzzer.

Organes :
- **Arrêt d'urgence** : bouton coup de poing Ø 22 mm à accrochage, **2 contacts NF** (ex. S208-031) **[À VÉRIFIER : contacts à ouverture forcée]**.
- **Capot** : 2 contacts indépendants (2 micro-rupteurs, ou un interrupteur de sécurité de capot à 2 contacts) ; connecteur 4 points sur la carte (2 boucles).
- **Interrupteur à clé** à 2 contacts NF, recommandé par l'IEC 60825-1 pour un appareil de classe 4 **[À VÉRIFIER : texte exact ; À DÉCIDER : présence]**.
- **Voyant d'émission** (LED « laser armé » allumée quand la bascule autorise et que la puissance laser est présente), également demandé par l'IEC 60825-1 pour la classe 4 **[À VÉRIFIER]**.
- **Bouton de réarmement** NO sur la face avant.
- Les moteurs ne font pas partie de la chaîne : ils ne sont pas la source de danger. Le logiciel les arrête quand la chaîne se déclenche.

#### Autres exigences
- Laser **éteint par défaut** : pull-down, broche hors strapping, PWM à 0 avant tout démarrage du Wi-Fi.
- **Perte de connexion du téléphone** pendant un tir → arrêt du travail (fonction logicielle, en plus de la chaîne).
- **Détection de flamme** obligatoire, puisque le pilotage à distance implique un fonctionnement sans surveillance directe. La caméra complète cette surveillance.
  - **On détecte la flamme, pas la fumée ni le gaz.** La découpe du contreplaqué produit en permanence de la fumée et du monoxyde de carbone (CO) : un détecteur de fumée ou de gaz se déclencherait à chaque découpe.
  - **MQ-7 écarté** (capteur de CO à oxyde d'étain chauffé) : il mesure le CO, présent en fonctionnement normal ; sa mesure n'est valable qu'à la fin d'un cycle de chauffe d'environ 150 s ; son élément chauffant consomme environ 150 mA en permanence et demande 24 à 48 h de rodage ; il est sensible à d'autres gaz. Même constat pour le MQ-2.
  - **Retenu : module capteur de flamme IR** (phototransistor 760–1100 nm, type YG1006, comparateur LM393, sorties analogique + numérique). Réponse en quelques ms, consommation de quelques mA. Le laser à 445 nm est hors de sa bande de sensibilité.
  - **Point dur : le point de découpe incandescent émet de l'IR**, comme une flamme. Parades :
    - côté matériel : retard RC sur la sortie numérique avant la bascule (signal soutenu > ~1 s) ;
    - côté logiciel : lecture de la **sortie analogique** sur l'ADC, courbe affichée sur le téléphone pour régler le seuil du potentiomètre, alerte précoce, éventuellement détection du **scintillement** d'une flamme (quelques Hz à ~20 Hz) ;
    - **placement** : sur une paroi du caisson, orienté vers le plateau, pas collé au point de découpe **[À ESSAYER : 1 ou 2 capteurs]** ;
    - réglage par essais : briquet (doit déclencher), découpe normale (ne doit pas déclencher).
  - **Câblage** : sortie analogique sur une broche **ADC1** (GPIO1 à 10 sur l'ESP32-S3) : l'ADC2 est partagé avec le Wi-Fi. Sortie numérique vers la chaîne de sécurité ; lue en diagnostic par l'expandeur. En phase 2, FluidNC voit la flamme à travers l'état de la bascule (GPIO7, entrée porte / arrêt d'urgence) (§4.5).
  - Alternatives plus sélectives, notées pour plus tard : capteur UV de flamme (Hamamatsu UVTron R2868, insensible aux braises et au laser, ~50 € **[À VÉRIFIER : prix]**) ; thermomètre IR MLX90614 (~10 €) pour repérer un point chaud.
- **Lunettes** certifiées **EN 207** couvrant 445 nm, OD ≥ 4 : pas nécessaires tant que le caisson et le verrouillage du capot sont en place (aucun tir possible caisson ouvert). **Obligatoires** dès qu'on travaille laser découvert ou caisson modifié. Ne pas se fier aux lunettes vertes livrées avec les modules bon marché **[À VÉRIFIER : références]**.
- **Peau** : le caisson supprime l'exposition. Pour mémoire, l'œil concentre la lumière sur la rétine (gain d'environ 100 000) alors que la peau ne concentre rien ; les seuils admissibles pour la peau sont de quelques centaines à plusieurs milliers de fois plus élevés selon la durée et la longueur d'onde (ordre de grandeur ANSI Z136.1 : ~200 mW/cm² en exposition longue) **[À VÉRIFIER]**. Restent dangereux : le faisceau direct et les reflets sur surfaces brillantes, tous deux confinés par le caisson.

### 6.2 Électrique
- Entrée 12 V, fusible (≈ 8–10 A d'après le §4.4), anti-inversion (MOSFET P), TVS, condensateur d'entrée. Les protections internes d'une alimentation (surintensité, surtension) protègent l'alimentation, pas la carte : on garde nos propres protections.
- Masses puissance / logique séparées, retours de courant moteurs hors de la zone ESP32.
- Antenne de l'ESP32 en bord de carte, sans cuivre dessous. L'acrylique laisse passer le Wi-Fi ; en revanche la **tôle** de protection et une éventuelle structure métallique l'atténuent fortement. Placer les antennes de la carte et de la caméra face à une paroi en acrylique, loin de la tôle **[À VÉRIFIER une fois le caisson monté]**.

### 6.3 PCB
- 2 ou 4 couches **[À DÉCIDER]** (4 couches ≈ même prix chez JLCPCB, bien meilleur pour les masses).
- Assemblage manuel (CMS ≥ 0603) ou externe **[À DÉCIDER]**.
- Points de test sur chaque rail et bus, et sur chaque nœud de la chaîne de sécurité ; connecteurs détrompés (JST-XH).
- Organes de face avant (AU, clé, réarmement, LEDs d'état) sur connecteurs, pas soudés sur la carte.
- Format et trous de fixation compatibles avec le caisson **[À VÉRIFIER]**.

### 6.4 Logiciel (phase 1)
- Tâches FreeRTOS : mouvement (priorité haute, cœur 1), réseau (cœur 0), supervision sécurité (lecture et alertes ; battement de cœur depuis la boucle principale).
- **Un module par fonction** (§2.3.1), chacun avec son interface et son programme de test ; dépendances dans un seul sens (application → pilotes).
- Pages web dans des fichiers HTML séparés, intégrés au firmware à la compilation, et prévisualisables sur PC sans la carte (mode démo).
- Git, un dépôt partagé.

### 6.5 Sobriété énergétique (exigence du cours)
- Drivers moteurs désactivés (EN) après inactivité : c'est le plus gros gain, car les moteurs consomment même à l'arrêt.
- **ESP32-CAM coupée par MOSFET** tant que le flux n'est pas regardé.
- Éclairage du caisson coupé hors travail et hors visionnage caméra.
- Suppression de l'écran : quelques centaines de mW de rétroéclairage en moins.
- Wi-Fi en modem-sleep au repos ; veille profonde avec réveil par un bouton.
- **Tableau de mesures** pour le rapport (gravure / repos / veille) : relevé à la main, au multimètre sur le 12 V ou au wattmètre secteur (l'INA226 a été retiré en V0.4).

---

## 7. Plan de validation (tests unitaires → rapport)
1. Continuité de masse et courts-circuits à l'ohmmètre.
2. Alimentation seule : 12 → 5 → 3,3 V, ondulation à l'oscilloscope, LEDs témoins ; essai d'inversion de polarité.
3. Programmation ESP32 (USB et HE10), clignotement d'une LED.
4. Bus : SPI SD, I2SO vers le 74HC595 (une LED par sortie, puis analyseur logique), UART ESP32-CAM.
5. Moteurs un par un, puis prise d'origine.
6. Sorties MOSFET LEDs / alimentation caméra / AUX (si présentes), sous charge.
7. **Laser en mode démo** : PWM vérifié à l'oscilloscope ou sur une LED. Essai de tir réel uniquement hors salle de TP, caisson fermé.
8. Wi-Fi : connexion à la box et au partage de connexion du téléphone, bascule vers le point d'accès de configuration, latence WebSocket, flux caméra (délai d'allumage, images/s, courant caméra coupée = 0 mA).
9. Influence du flux vidéo sur la gravure : gigue des pas avec et sans flux (contrôle, attendu nul en mode client).
10. **Chaîne de sécurité** (laser remplacé par une LED + mesure de la tension d'alimentation laser) :
    - chaque déclencheur seul (capot ×2, AU, clé, flamme, chien de garde) → voie 1 et voie 2 coupées, bascule verrouillée ;
    - déverrouiller l'AU ou refermer le capot → rien ne redémarre ;
    - réarmement refusé si une boucle est ouverte, et refusé **si le PWM est actif** ;
    - ESP32 volontairement figé avec PWM actif → déclenchement par le chien de garde ;
    - mise sous tension → bascule en « bloqué » ;
    - fil coupé, connecteur débranché → déclenchement ;
    - chaque voie testée seule (interrupteur de puissance shunté → la voie 2 bloque le TTL ; buffer forcé → la voie 1 coupe la puissance) ;
    - temps de coupure mesuré à l'oscilloscope.
11. Capteur de flamme : briquet à plusieurs distances (doit déclencher), découpe réelle de contreplaqué (ne doit pas déclencher), temps de réaction mesuré, réglage du retard RC.
12. Buzzer sur connecteur JST : bips d'alarme ; essai d'un module ampli sur le même connecteur (bonus).
13. Intégration : tracé d'un carré, coupure sur flamme simulée (briquet devant le capteur, laser simulé).
14. **Interface web (V0.6)**, sur Android, iOS et PC :
    - croix directionnelle : chaque bouton, pas de 1 et de 10, sens et distance mesurés ; mouvement refusé en alarme ;
    - ventilateur : allumage/extinction, état correct après rechargement de la page ;
    - états affichés : Wi-Fi (couper la box), fonctionnement (provoquer chaque état), fins de course (appui à la main) ;
    - alerte incendie : briquet devant le capteur → buzzer, son et bandeau sur la page, délai mesuré ;
    - page fichiers : liste conforme au contenu de la SD ;
    - page journal : chaque événement des tests précédents apparaît, horodaté.
15. **Modules** : chaque programme de test de module (§2.3.1) passe seul ; résultats reportés dans le rapport.

---

## 8. Planning — **[À DÉCIDER : calendrier du cours]**
| Jalon | Contenu |
|---|---|
| J1 | Cahier des charges figé + synoptique validé par TB/RP |
| J2 | Proto sur le **DevKit ESP32 classique déjà possédé** pour la logique (le brochage S3 n'y est pas validable) ; achat d'un **DevKit ESP32-S3 reporté** (décision du 2026-12-07), le brochage sera validé directement sur le PCB **pendant** la conception du schéma. **Banc firmware (1 soirée)** : driver A4988 + 74HC595 + 1 moteur + LED à la place du laser, **FluidNC 4.x S3** (YAML) testé avec LaserGRBL en USB et Telnet (`$$`, déplacements, puissance) → validation du S3 et de l'I2SO **avant le routage**. Maquette de la chaîne de sécurité sur breadboard. |
| J3 | Schéma électrique + revue |
| J4 | Routage + commande du PCB (fabrication ~1–2 semaines) ; construction du caisson en parallèle |
| J5 | Montage + tests unitaires |
| J6 | Firmware démo + intégration + rapport |

---

## 9. Budget — **PLAFOND : 200 € (phase 1)** **[À VÉRIFIER : prix]**
Déjà possédé (0 €) : ESP32 DevKit, ESP32-CAM + MB, compresseur (phase 2), alimentation 12 V et moteurs de l'imprimante.

| Poste | Enveloppe cible | Remarque |
|---|---|---|
| Imprimante 3D d'occasion | **55 €** | Acquis (moteurs, courroies, fins de course, alim 12 V 180 W récupérés) |
| Module laser Laser Tree LT-20W-A | 45 € | **Le poste le plus variable** : comparer, vérifier puissance optique réelle et tension d'alimentation |
| PCB ×5 + composants (dont chaîne de sécurité, 74HC595) | 35 € | Commande groupée chez JLCPCB/LCSC pour mutualiser le port |
| Drivers A4988 ×3 | 0 € | Récupérés sur la GT2560 (V0.5) |
| Caisson : structure récupérée + face/capot en acrylique orange + tôle | 25 € | Tout acrylique orange ≈ 60–120 € : hors budget (§2.6) |
| Arrêt d'urgence, contacts de capot ×2, bouton de réarmement | 10 € | Sans interrupteur à clé (voir leviers) |
| Ventilateur 12 V + bout de gaine | 6 € | |
| Capteurs de flamme ×2, module buzzer, connecteurs JST, câbles | 7 € | Commandés avec le reste pour éviter des frais de port à 13 € pour un article à 0,50 € |
| Plateau de découpe (tôle ou grille de récupération) | 0–5 € | Un nid d'abeille neuf coûte 15–25 € |
| DevKit ESP32-S3 | 0 € | **Achat reporté** (2026-12-07) : on travaille directement avec le module N16 sur le PCB |
| **Total** | **≈ 183–188 €** | Pas de marge : chaque dépassement doit être compensé |

Leviers si ça déborde (du moins pénalisant au plus pénalisant) :
1. **Frais de port** : regrouper les commandes (AliExpress « Choice » avec livraison offerte au-delà d'un seuil, LCSC avec le PCB).
2. **Interrupteur à clé** retiré (~6–8 €) : la sécurité repose sur le capot verrouillé + l'arrêt d'urgence. Le connecteur reste prévu sur le PCB.
3. **Lunettes EN 207** non achetées tant que le caisson et le verrouillage sont en place : le capot verrouillé empêche tout tir caisson ouvert. Obligatoires si un jour on travaille laser découvert.
4. **Récupération** : chutes d'acrylique orange (makers, fablab, plasturgistes), tôle, visserie.

Économies déjà faites par rapport à la V0.2 : écran tactile (10–20 €), ampli et haut-parleur, électrovanne et sortie AUX2, TMC2209 (A4988 récupérés).

---

## 10. Questions ouvertes
1. Durée du projet, nombre de séances, date de rendu ?
2. Binôme accepté par les encadrants ?
3. ~~Modèle de l'imprimante~~ : Geeetech Prusa I3 Pro B (résolu). Moteurs 42SHD0034-20B : 1,0 A, 1,8°, ≥ 0,3 N·m ; drivers A4988 récupérés (voir `inventaire_GT2560.xlsx`). Résolu.
4. ~~Sorties lentes : 74HC595 en I2S ou expandeur I2C ?~~ Résolu en V0.5 (§4.5) : STEP/DIR sur 74HC595 en I2S, tout le reste en GPIO directs, PCA9535 retiré.
5. Arduino/PlatformIO ou ESP-IDF : contrainte du cours ?
6. Assemblage PCB manuel ou externe ? 2 ou 4 couches ?
7. ~~Connecteur laser 2 broches~~ : inutile, le LT-20W-A se commande en PWM 3 broches. Résolu.
8. Les encadrants attendent-ils un protocole IoT particulier (MQTT…) en plus du Wi-Fi/WebSocket ?
9. Caisson : tout en acrylique orange (hors budget) ou structure récupérée + face/capot orange ? Densité optique de la plaque à 445 nm ?
10. ~~Sortie AUX2 pour l'électrovanne d'air assist~~ : non (V0.5). Résolu.
11. Interrupteur à clé : on le garde ?
12. Connecteur d'extension écran : SPI ou UART, selon les broches restantes ?
13. Chaîne de sécurité : schéma détaillé à valider (choix de la bascule, du chien de garde, de l'interrupteur de puissance), puis maquette sur breadboard.
14. ~~(V0.6) « Qualité propre pour une img/s »~~ → **réglé** : meilleure qualité possible, minimum 3 img/s (§3.1).
15. (V0.6) Croix directionnelle : pas en mm ? Mêmes pas (1 / 10) pour Z, ou plus fins ?
16. (V0.6) Vidéo : WebSocket (validé par le prototype) ou MJPEG ?
