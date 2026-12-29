# Alkuone — plan (version Nintendo Switch de Reboot Launcher)

Etat : **v0.2.0** = NRO Switch (libnx + curl, UI Aurore / Cadran), installation des patchs
(Fortnite NSO, bypass SSL CA, NIFM, hosts Atmosphere, UECommandLine.txt), OTA.
Le backend et le game server restent sur le PC pour l'instant (relais
`pc/reboot-lan-proxy.py` pour le port 443 -> 3551).

## 1. Ce que fait Reboot aujourd'hui (Windows)

| Brique | Actuel | Role |
|---|---|---|
| Launcher GUI/CLI | Flutter/Dart (`gui/`, `cli/`, `common/`) | Telecharge les builds, lance le jeu, gere les comptes |
| Backend auth/matchmaking | Lawin backend (Node.js) embarque | Auth, profils, matchmaking, XMPP (port 3551 HTTP, 80 WS), MCP |
| Serveur de jeu | `Reboot.dll` (x64, S3-S15) injecte dans Fortnite | Logique serveur dans le processus du jeu, port 7777 UDP |
| Autres DLL injectees | console, auth (SSL pinning bypass), memory leak | Contourne les protections |
| Hote | 2 instances de Fortnite : une headless = serveur, l'autre = client | + UPnP pour le port |

## 2. Ce que "tout sur la console" implique

Quatre briques a porter sur Switch (ARM64, Horizon OS, Atmosphere) :

1. **UI** : NRO. Pas de Flutter sur Switch -> C++ avec libnx + Aurore / Cadran (fait en v0.2.0).
2. **Backend** : Node.js ne tourne pas sur Switch -> reecrire en C++ les endpoints utiles
   (HTTP 443 TLS, WebSocket 80, XMPP). Base : SQLite ou fichiers JSON sur la SD (pas de MongoDB).
3. **Serveur de jeu** : `Reboot.dll` est x64/Windows. Le jeu Switch est un NSO ARM64.
   -> porter la logique en ARM64 et l'injecter par patch NSO (exefs_patches)
   ou par un sysmodule. C'est la partie la plus lourde (~70 % de l'effort).
4. **Lancement du jeu** : `appletRequestLaunchApplication(010025400AECE000)` + ecriture de
   `UECommandLine.txt` (fait), patchs NSO FortPatcher-NX (fait), bypass SSL via
   `disable_ca_verification` sur le sysmodule ssl (fait), hosts Atmosphere (fait).

## 3. Contraintes cles

- **Une seule instance de jeu a la fois** sur une Switch. Le mode "serveur headless + client"
  de Reboot est impossible sur une seule console.
  - Solo/local : serveur **dans le meme processus** que le client (listen server + bots).
  - LAN : console A heberge (headless), console B joue (le jeu doit etre joint par IP).
- **RAM** : 4 Go, ~3 Go utiles.
- **Versions** : Fortnite Switch existe de 4.3 a 40.x ; Reboot vise S3-S15 (S20+ instable).
  Les patchs embarquess couvrent 4.3 a 40.x ; les builds Reboot vont de 1.7.2 a 30.10.
- **DNS** : Atmosphere `dns.mitm` redirige les domaines via `/atmosphere/hosts/*.txt`
  (le hosts ne change pas le port : le jeu utilise 443/80).
- **Licences** : Reboot = BSD-3, FortPatcher-NX = MIT, exefs_patches = voir README.

## 4. Decisions a trancher

1. Version cible de Fortnite Switch pour le portage du serveur de jeu (ex. 10.40).
2. Solo uniquement ou LAN multi-console aussi ?
3. Backend C++ : ecrit depuis zero ou base sur LawinServer / le backend Syndicate ?
4. Auth Epic reelle (Device Auth) ou comptes locaux seulement (pour l'instant : comptes locaux Reboot) ?

## 5. Phases

- **P0 — Preuve de faisabilite** : NRO + patchs + hosts + relais PC. *(v0.2.0 : code et UI faits,
  pas encore testes sur console.)*
- **P1 — Backend natif** : porter les endpoints utiles en C++ (auth, profils, matchmaking,
  XMPP), TLS 443, stockage SQLite. Test sur PC, puis compilation Switch.
- **P2 — Lanceur + UI** : deja en place, a enrichir (comptes, profils).
- **P3 — Serveur de jeu dans le processus** : porter l'essentiel de Reboot (monde, joueurs, armes,
  bots) en ARM64, injecte par patch NSO / sysmodule. Partir d'un mode "warm-up + bots".
- **P4 — Integration console** : tout dans un seul NRO + service, test memoire, mode LAN.
- **P5 — Finition** : multi-versions, reglages.

## 6. Risques

- P3 (port ARM64 du serveur de jeu) = 70 % de l'effort. Le SDK/offsets Switch different de Windows.
- Bypass SSL sur Switch : passe par le sysmodule `ssl` (pas le NSO du jeu) ; a confirmer
  sur console que Fortnite utilise bien ce service pour ses requetes HTTPS.
- Memoire sur une seule console en mode "tout dans le processus".
- Le bypass CA desactive la verification TLS pour tout le systeme (documente dans le README).
