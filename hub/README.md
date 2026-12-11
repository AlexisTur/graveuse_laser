# Hub : interface web de la graveuse laser (prototype)

Prototype de l'interface web décrite dans le cahier des charges V0.6 (§3.1). Il tourne sur un **ESP32 classique** en attendant la carte ESP32-S3.

Le hub :
- se connecte au Wi-Fi de la maison et sert les pages sur **http://esp32-hub.local/** ;
- trouve l'ESP32-CAM sur le réseau. **La vidéo ne passe pas par le hub** : le navigateur se connecte directement à la caméra ;
- **simule la machine** : déplacements, fins de course, ventilateur et alerte incendie. Il n'y a ni moteurs ni capteurs sur le hub.

```
Téléphone / PC ──► Hub (pages, état de la machine, journal)    http://esp32-hub.local/
       │
       └────────► ESP32-CAM (images JPEG par WebSocket)          ws://<adresse caméra>/ws
                  (adresse donnée par le hub : GET /camip)
```

## Organisation du code : un module par fonction (§2.3.1)

| Fichier | Rôle |
|---|---|
| `main/main.c` | Initialise les modules dans l'ordre. Aucune logique. |
| `main/journal.c/.h` | Lignes horodatées `12:04:31 [module] message`, 200 gardées en mémoire, envoyées à la page journal |
| `main/wifi.c/.h` | Connexion à la box, nouvel essai toutes les 5 s, nom `.local` (mDNS), heure par Internet |
| `main/camera.c/.h` | Recherche de la caméra (`esp32-cam.local`) toutes les 10 s |
| `main/etat_machine.c/.h` | État de fonctionnement et commandes (`machine_jog()`…). **Simulé** sur le hub |
| `main/serveur_web.c/.h` | Pages, `/camip`, WebSocket `/ws` (messages JSON décrits dans `serveur_web.h`) |
| `main/pages/` | Pages web, **intégrées au firmware à la compilation** |

Règles à respecter :
1. Dépendances dans un seul sens. `serveur_web` → `etat_machine` → (pilotes sur la carte S3). Un pilote ne connaît jamais la page web.
2. La page ne parle qu'à `etat_machine`.
3. Les messages passent par `journal_ecrire("module", ...)`, pas par `printf`.

Chaque `.h` commence par un bloc qui explique le rôle du module et comment l'utiliser.

## Pages web (`main/pages/`)

| Fichier | Contenu |
|---|---|
| `principale.html` | Vidéo 640×480, croix directionnelle (pas de 1 / 10 mm, aussi au clavier), ventilateur, fins de course |
| `fichiers.html` | Fichiers de la carte SD (le hub n'en a pas : « carte absente ») |
| `journal.html` | Terminal du journal (pause, copier, effacer l'affichage) |
| `commun.js` | Connexion à la machine, bandeau (Wi-Fi, état), alerte incendie, **simulation du mode démo** |
| `style.css` | Thème laser commun |

### Travailler sur les pages sans les cartes (mode démo)
Ouvrir `main/pages/principale.html` dans un navigateur : la machine et la caméra sont simulées. Un bandeau jaune permet de simuler un incendie ou un réarmement. Le mode démo se déclenche quand la page est ouverte depuis le disque, ou quand on ajoute `?demo` à l'adresse.

Après une modification, il faut **recompiler et reflasher le hub** pour qu'elle apparaisse sur la carte.

## Configuration

Dans `menuconfig`, rubrique « Hub - Wi-Fi de la maison ». Les valeurs sont stockées dans `sdkconfig`, **qui n'est pas envoyé sur Git** : chacun saisit ses propres identifiants.
- `HUB_HOME_WIFI_SSID` / `HUB_HOME_WIFI_PASSWORD` : réseau de la maison (2,4 GHz) ;
- `HUB_HOSTNAME` : nom du hub (`esp32-hub` → http://esp32-hub.local/) ;
- `HUB_CAM_HOSTNAME` : nom de la caméra à chercher (`esp32-cam`). Doit correspondre au `CAM_HOSTNAME` de la caméra.

`sdkconfig.defaults` active le WebSocket et porte la taille maximale des en-têtes HTTP à 2048 octets. Avec la limite par défaut (512 octets), les navigateurs de PC reçoivent une erreur 431.

## Compiler et flasher

Depuis le dossier `hub`, avec l'extension ESP-IDF de VS Code, ou en ligne de commande :
```
idf.py build
idf.py -p COM5 flash monitor
```
Si la carte ne répond pas (« No serial data received ») : débrancher puis rebrancher, ou maintenir **BOOT** pendant « Connecting… ».

## Ajouter…

- **Une commande** (ex. éclairage) :
  1. une fonction dans `etat_machine.h/.c` (ex. `machine_eclairage(bool)`) ;
  2. une branche dans `executer()` de `serveur_web.c` ;
  3. le champ dans `json_etat()` ;
  4. le bouton dans la page ;
  5. le même comportement dans `simulation.recevoir()` de `commun.js`, pour le mode démo.
- **Une page** :
  1. le fichier dans `main/pages/` ;
  2. une entrée dans `EMBED_TXTFILES` de `main/CMakeLists.txt` ;
  3. une ligne `FICHIER()` et une ligne dans `PAGES[]` de `serveur_web.c` ;
  4. un lien dans le `<nav>` de chaque page.
- **Un état de fonctionnement** : l'enum `etat_t`, les tableaux `NOMS` et `LIBELLES` de `etat_machine.c`, et `ETATS` dans `commun.js`. **Les quatre listes doivent rester dans le même ordre.**

## Passage sur la carte ESP32-S3

On garde `etat_machine.h` tel quel. Seul le corps des fonctions de `etat_machine.c` change : il appellera les modules pilotes (`moteurs`, `fins_course`, `ventilateur`, `flamme`, `securite`…). Les pages et `serveur_web` ne changent pas.

## Limites connues

- Firmware rempli à 89 % de sa partition de 1 Mo : passer à une table de partitions plus grande si on ajoute beaucoup de choses.
- Le son de l'alerte ne sort qu'après un premier contact avec la page (règle des navigateurs), et pas si le téléphone est verrouillé. **Le buzzer de la machine reste l'alerte principale.**
