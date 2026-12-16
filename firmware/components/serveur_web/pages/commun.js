/*
 * Script commun aux pages de la graveuse.
 *  - connexion WebSocket a la machine (ws://<hub>/ws), messages JSON du cahier des charges (§5) ;
 *  - bandeau : etat du Wi-Fi et etat de fonctionnement ;
 *  - alerte incendie sur toutes les pages : bandeau plein ecran + son ;
 *  - mode demo : si la page est ouverte depuis le disque (ou avec ?demo), la machine est simulee.
 *
 * Utilisation dans une page (voir principale.html, fichiers.html, journal.html) :
 *   1. le <body> porte data-page="principale" | "fichiers" | "journal" (onglet actif du menu) ;
 *   2. le bandeau contient les pastilles id="p-wifi" et id="p-etat" ;
 *   3. <script src="commun.js"></script> puis le script de la page, qui s'abonne aux evenements :
 *        machine.on('etat', e => ...)        etat complet recu (e.etat, e.wifi, e.fdc, e.ventilo, e.pos, e.alerte)
 *        machine.on('log', ligne => ...)     nouvelle ligne du journal
 *        machine.on('journal', lignes => ...) historique, a la connexion
 *        machine.on('fichiers', m => ...)    liste des fichiers (m.fichiers, m.carte)
 *        machine.on('connexion', ok => ...)  connexion a la machine etablie / perdue
 *      et envoie des commandes : machine.envoyer({ cmd: 'jog', axe: 'X', pas: 10 }).
 *   La connexion demarre au chargement de la page (DOMContentLoaded, en bas du fichier),
 *   donc APRES que le script de la page s'est abonne.
 *
 * Format des messages : voir serveur_web.h (hub) et le cahier des charges §5.
 */

/* Raccourci : $('id') = document.getElementById('id') */
const $ = id => document.getElementById(id);
/* Mode demo : page ouverte depuis le disque (file:) ou adresse terminee par ?demo */
const DEMO = !/^https?:$/.test(location.protocol) || new URLSearchParams(location.search).has('demo');

/* Etats de fonctionnement : nom recu de la machine -> [texte affiche, couleur de la pastille].
 * Doit suivre la liste NOMS de etat_machine.c (hub). */
const ETATS = {
  demarrage: ['Démarrage', 'attente'], pret: ['Prêt', 'ok'], mouvement: ['En mouvement', 'ok'],
  gravure: ['En gravure', 'ok'], securite: ['Sécurité déclenchée', 'erreur'], incendie: ['Incendie', 'erreur'],
  defaut: ['Défaut', 'erreur'], veille: ['Veille', 'attente'],
};

/* ---------- Machine : etat recu + envoi de commandes ---------- */
const machine = {
  etat: {},               /* dernier etat connu : etat, wifi, fdc, ventilo, pos, alerte */
  connectee: false,
  _ecouteurs: {},
  on(type, fn) { (this._ecouteurs[type] ||= []).push(fn); },
  _emettre(type, v) { (this._ecouteurs[type] || []).forEach(fn => fn(v)); },
  envoyer(cmd) { DEMO ? simulation.recevoir(cmd) : (this._ws?.readyState === 1 && this._ws.send(JSON.stringify(cmd))); },

  /* Un message de la machine (deja decode). Un meme message peut contenir plusieurs parties :
   * chacune declenche son evenement. Les champs d'etat sont fusionnes dans machine.etat, ce qui permet
   * a la machine de n'envoyer qu'une partie de l'etat si elle le souhaite. */
  _recevoir(m) {
    if (m.log !== undefined) this._emettre('log', m.log);
    if (m.journal !== undefined) this._emettre('journal', m.journal);
    if (m.fichiers !== undefined) this._emettre('fichiers', m);
    const cles = Object.keys(m).filter(k => !['log', 'journal', 'fichiers', 'carte'].includes(k));
    if (cles.length) { cles.forEach(k => this.etat[k] = m[k]); this._emettre('etat', this.etat); }
  },
  _connexion(ok) { this.connectee = ok; this._emettre('connexion', ok); afficherBandeau(); },

  /* Connexion au WebSocket du hub (meme adresse que la page). En cas de coupure : nouvel essai
   * toutes les 2 s, indefiniment (le hub peut redemarrer ou le Wi-Fi tomber). */
  demarrer() {
    if (DEMO) { simulation.demarrer(); return; }
    const ws = this._ws = new WebSocket('ws://' + location.host + '/ws');
    ws.onopen = () => this._connexion(true);
    /* Page ouverte et visible : la machine retarde sa mise en veille (module veille) */
    clearInterval(this._presence);
    this._presence = setInterval(() => document.visibilityState === 'visible' && this.envoyer({ cmd: 'presence' }), 60000);
    ws.onmessage = e => { try { this._recevoir(JSON.parse(e.data)); } catch (err) { console.warn('Message illisible', e.data); } };
    ws.onclose = () => { this._connexion(false); setTimeout(() => this.demarrer(), 2000); };
  },
};

/* ---------- Bandeau : Wi-Fi et etat de fonctionnement ---------- */
function pastille(id, texte, classe) { const p = $(id); if (p) { p.textContent = texte; p.className = 'pastille ' + (classe || ''); } }

function afficherBandeau() {
  const e = machine.etat;
  if (!machine.connectee) {
    pastille('p-wifi', 'Wi-Fi : –', '');
    pastille('p-etat', 'Machine injoignable', 'erreur');
    return;
  }
  const w = e.wifi || {};
  if (w.connecte) pastille('p-wifi', `Wi-Fi ${w.ssid || ''} · ${w.rssi} dBm`, w.rssi < -75 ? 'attente' : 'ok');
  else if (w.mode === 'ap') pastille('p-wifi', 'Point d\'accès de configuration', 'attente');
  else pastille('p-wifi', 'Wi-Fi déconnecté', 'erreur');
  const [texte, classe] = ETATS[e.etat] || ['État inconnu', 'attente'];
  pastille('p-etat', texte, classe);
}
machine.on('etat', afficherBandeau);

/* ---------- Navigation ---------- */
function preparerNavigation() {
  document.querySelectorAll('nav a').forEach(a => {
    const page = a.dataset.page;
    if (document.body.dataset.page === page) a.classList.add('actif');
    if (DEMO) a.href = page + '.html' + location.search;   /* hors du hub : fichiers locaux, ?demo conserve */
  });
}

/* ---------- Alerte incendie : bandeau plein ecran + son ---------- */
let audio = null, sonTimer = null;

function preparerAlerte() {
  document.body.insertAdjacentHTML('beforeend', `
    <div class="alerte" id="alerte" role="alertdialog" aria-live="assertive">
      <div><b>INCENDIE</b><p>Flamme détectée dans le caisson. Le laser est coupé et bloqué. Acquitter une fois la flamme éteinte.</p>
      <button id="acquitter">Acquitter l'alerte</button></div>
    </div>
    <button class="bouton son" id="activer-son">🔇 Activer le son des alertes</button>`);
  $('acquitter').onclick = () => machine.envoyer({ cmd: 'acquitter' });
  /* Les navigateurs bloquent le son tant que l'utilisateur n'a pas touche la page */
  const debloquer = () => {
    if (!audio) audio = new (window.AudioContext || window.webkitAudioContext)();
    audio.resume();
    $('activer-son').hidden = true;
  };
  $('activer-son').onclick = debloquer;
  document.addEventListener('pointerdown', debloquer, { once: true });
}

/* Un bip genere par le navigateur (Web Audio) : pas de fichier son a stocker dans le firmware */
function bip(freq, duree) {
  if (!audio || audio.state !== 'running') return;
  const o = audio.createOscillator(), g = audio.createGain();
  o.type = 'square'; o.frequency.value = freq; g.gain.value = 0.15;
  o.connect(g).connect(audio.destination);
  o.start(); o.stop(audio.currentTime + duree);
}

/* Alerte affichee tant que la machine envoie alerte = "incendie" : c'est la machine qui decide,
 * le bouton "Acquitter" ne fait que lui demander de l'effacer. Son : deux tons toutes les 0,7 s. */
machine.on('etat', e => {
  const active = e.alerte === 'incendie';
  $('alerte').classList.toggle('visible', active);
  if (active && !sonTimer) sonTimer = setInterval(() => { bip(880, .25); setTimeout(() => bip(660, .25), 300); }, 700);
  if (!active && sonTimer) { clearInterval(sonTimer); sonTimer = null; }
});

/* ---------- Simulation de la machine (mode demo) ----------
 * Imite le hub pour travailler les pages sans carte : recoit les memes commandes (recevoir) et
 * renvoie les memes messages (via machine._recevoir). Garder son comportement proche de
 * etat_machine.c, sinon la demo et la vraie machine divergent.
 * Ajoute aussi un bandeau jaune avec des boutons pour provoquer un incendie ou ouvrir le capot. */
const simulation = {
  courses: { x: 200, y: 200, z: 150 },           /* courses de la Prusa i3 Pro B, en mm [a verifier] */
  e: { etat: 'demarrage', wifi: { connecte: true, ssid: 'Box-demo', rssi: -58 },
       fdc: { x: true, y: true, z: true }, ventilo: false, pos: { x: 0, y: 0, z: 0 }, alerte: '',
       secu: { capot: true, alim: true, defauts: 0 } },
  lignes: [],

  envoyerEtat() { machine._recevoir(JSON.parse(JSON.stringify(this.e))); },
  log(module, texte) {
    const l = new Date().toLocaleTimeString('fr-FR') + ` [${module}] ${texte}`;
    this.lignes.push(l); if (this.lignes.length > 200) this.lignes.shift();
    machine._recevoir({ log: l });
  },
  changer(etat) { this.e.etat = etat; this.log('etat_machine', 'état : ' + ETATS[etat][0]); this.envoyerEtat(); },

  recevoir(c) {
    this.log('serveur_web', 'commande reçue : ' + JSON.stringify(c));
    if (c.cmd === 'jog') {
      if (!['pret', 'mouvement'].includes(this.e.etat)) { this.log('etat_machine', 'déplacement refusé : machine ' + ETATS[this.e.etat][0].toLowerCase()); return; }
      const a = c.axe.toLowerCase(), avant = this.e.pos[a];
      this.e.pos[a] = Math.min(this.courses[a], Math.max(0, avant + c.pas));
      if (this.e.pos[a] === avant) { this.log('moteurs', `${c.axe} déjà en butée`); return; }
      this.changer('mouvement');
      setTimeout(() => {
        this.e.fdc[a] = this.e.pos[a] === 0;
        this.log('moteurs', `${c.axe} ${c.pas > 0 ? '+' : ''}${c.pas} mm → ${c.axe} = ${this.e.pos[a]} mm`);
        this.changer('pret');
      }, 150 * Math.abs(c.pas) ** .5);
    } else if (c.cmd === 'ventilo') {
      this.e.ventilo = !!c.on; this.log('ventilateur', c.on ? 'allumé' : 'éteint'); this.envoyerEtat();
    } else if (c.cmd === 'eclairage') {
      this.e.eclairage = +c.pct || 0; this.log('eclairage', this.e.eclairage + ' %'); this.envoyerEtat();
    } else if (c.cmd === 'origine') {
      this.e.pos = { x: 0, y: 0, z: this.e.pos.z }; this.e.fdc.x = this.e.fdc.y = true; this.e.origine = true;
      this.log('etat_machine', 'origine faite'); this.envoyerEtat();
    } else if (c.cmd === 'camera') {
      this.log('camera', c.on ? 'caméra simulée déjà allumée' : 'caméra simulée : extinction ignorée');
    } else if (c.cmd === 'acquitter') {
      this.e.alerte = ''; this.log('etat_machine', 'alerte acquittée depuis la page');
      if (this.e.etat === 'incendie') this.log('securite', 'battement repris');
      this.changer(this.e.secu.capot ? 'pret' : 'securite');
    } else if (c.cmd === 'capot') {                /* bouton du bandeau de demo */
      this.e.secu.capot = !this.e.secu.capot;
      this.log('securite', 'capot ' + (this.e.secu.capot ? 'fermé' : 'OUVERT'));
      if (this.e.etat !== 'incendie') this.changer(this.e.secu.capot ? 'pret' : 'securite');
    } else if (c.cmd === 'fichiers') {
      machine._recevoir({ carte: true, fichiers: [
        { nom: 'logo_eseo.nc', taille: 48213, date: '2026-12-08 18:42' },
        { nom: 'plaque_porte.gcode', taille: 215880, date: '2026-12-09 21:05' },
        { nom: 'test_carre_20mm.nc', taille: 1532, date: '2026-12-10 09:12' },
        { nom: 'boite_decoupe_3mm.gcode', taille: 932411, date: '2026-12-10 14:30' },
      ] });
    }
  },

  demarrer() {
    document.body.classList.add('mode-demo');
    document.body.insertAdjacentHTML('afterbegin', `
      <div class="demo">Mode démo : machine et caméra simulées
        <button class="bouton" id="sim-feu">Simuler un incendie</button>
        <button class="bouton" id="sim-capot">Ouvrir / fermer le capot</button></div>`);
    $('sim-feu').onclick = () => {
      this.e.alerte = 'incendie'; this.log('flamme', 'FLAMME detectee par le capteur 1 (85 %)');
      this.log('securite', 'battement arrêté : laser bloqué par le matériel'); this.log('buzzer', 'alarme incendie'); this.changer('incendie');
    };
    $('sim-capot').onclick = () => this.recevoir({ cmd: 'capot' });
    machine._connexion(true);
    this.log('main', 'démarrage du firmware (simulation)');
    this.log('wifi', 'connecté à "Box-demo", signal -58 dBm');
    this.envoyerEtat();
    machine._recevoir({ journal: this.lignes.slice() });
    setTimeout(() => this.changer('pret'), 600);
    setInterval(() => { this.e.wifi.rssi = -55 - Math.round(Math.random() * 8); this.envoyerEtat(); }, 3000);
  },
};

/* ---------- Demarrage commun ---------- */
document.addEventListener('DOMContentLoaded', () => {
  preparerNavigation();
  preparerAlerte();
  afficherBandeau();
  machine.demarrer();
});
