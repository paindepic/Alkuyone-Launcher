# Alkuone

Version Nintendo Switch du lanceur Reboot (projet **Alkuone**). Version 0.2.0 :
NRO libnx + libcurl, interface graphique **Aurore / Cadran** (verre givré sur
fond aurore, rail de navigation, cartes, logo et nom dans l'en-tete), installation
des patchs qui redirigent Fortnite Switch vers un serveur Reboot local, et mise
a jour OTA.

Le backend et le game server tournent encore sur le PC (voir plus bas).
Le portage du backend et du serveur de jeu dans la console est la suite du plan
(`PLAN.md`).

## Ce que fait Alkuone

| Fonction | Detail |
|---|---|
| Patchs Fortnite NSO | Copie tels quels les 120 fichiers `.ips` officiels de la release FortPatcher-NX (`all_patches.zip`, tag `v20260515-2daa5a5`), pour toutes les versions de 4.3.0 a 40.40. Active NIFM et le nom de sauvegarde PC. |
| Bypass SSL CA | Installe les patchs exefs du sysmodule `ssl` (`disable_ca_verification`) qui coupent la verification des certificats. |
| Patch NIFM | Installe `nfim_ctest` (saute le test de connexion reseau). |
| Redirection | Ajoute un bloc dans `/atmosphere/hosts/*.txt` : `*.epicgames.com`, `*.epicgames.dev`, `*.fortnite.com`, `*.unrealengine.com` -> IP du serveur. |
| Ligne de commande | Ecrit `sdmc:/atmosphere/contents/010025400AECE000/romfs/UECommandLine.txt` avec les arguments d'auth Reboot (`AUTH_TYPE=epic`, `AUTH_LOGIN`, `AUTH_PASSWORD`). Sauvegarde l'original. |
| Lancement | `appletRequestLaunchApplication(010025400AECE000)`. |
| OTA | Verifie `version` sur GitHub, telecharge `Alkuone.nro` de la derniere release, verifie le SHA-256, remplace le NRO et redemarre via `envSetNextLoad`. |
| Restauration | Supprime les patchs, retire le bloc hosts et remet le `UECommandLine.txt` d'origine. |

## Fichiers sur la carte SD

```
/switch/Alkuone/Alkuone.nro          l'application (NRO)
/switch/Alkuone/config.ini           configuration (cree au 1er lancement)
/switch/Alkuone/UECommandLine.orig   sauvegarde de la ligne de commande d'origine
/atmosphere/hosts/default.txt        bloc "# >>> Alkuone" ajoute par l'application
/atmosphere/exefs_patches/alkuone_fortnite/                    patchs NSO Fortnite
/atmosphere/exefs_patches/alkuone_disable_ca_verification/     bypass SSL (sysmodule ssl)
/atmosphere/exefs_patches/alkuone_nfim_ctest/                  bypass test NIFM
/atmosphere/contents/010025400AECE000/romfs/UECommandLine.txt  ligne de commande du jeu
```

Tout est regenerable : le menu "Restaurer l'etat d'origine" enleve les patchs.

## Configuration (`config.ini`)

```ini
server_ip=192.168.1.50     # IPv4 du PC qui heberge le serveur Reboot (ou 127.0.0.1 plus tard)
username=Player            # AUTH_LOGIN (si password vide -> Player@projectreboot.dev)
password=Rebooted          # AUTH_PASSWORD (vide -> Rebooted)
ota_repo=owner/repo        # depot GitHub des releases Alkuone, vide = OTA desactivee
auto_update_check=true     # verification OTA au demarrage
```

Modifiable sur la console (page "Serveur") ou sur PC.

## Utilisation

1. Copie `Alkuone.nro` dans `sdcard:/switch/Alkuone/Alkuone.nro`.
2. Atmosphère doit avoir son `loader` (cas normal avec hekate/Atmosphère).
3. Lance Alkuone (de preference en mode memoire complete : maintiens `R` en lancant hbmenu).
4. Page "Serveur" : mets l'IP du PC et le depot OTA si besoin.
5. Page "Patchs" (ou carte "Version de Fortnite" sur "Jouer") : "Installer / mettre a jour les patchs".
6. Redemarre la console (Atmosphere lit les patchs NSO et le fichier hosts au demarrage).
7. Page "Jouer" : "Lancer Fortnite".

Le jeu se connecte alors au serveur Reboot du PC.

## Cote PC : serveur Reboot local

Les domaines Epic sont rediriges vers l'IP du PC, mais Fortnite parle HTTPS
(port 443) alors que LawinServer ecoute en HTTP sur 3551.
`pc/reboot-lan-proxy.py` fait le pont (TLS 443 -> 3551, WebSocket -> port 80) :

```
openssl req -x509 -newkey rsa:2048 -nodes -keyout key.pem -out cert.pem -days 3650 -subj "/CN=alkuone"
python pc/reboot-lan-proxy.py --cert cert.pem --key key.pem
```

- Autorise le port 443 (et 80/3551/7777 UDP) dans le pare-feu Windows.
- Lance le backend Reboot (LawinServer) sur le PC : port 3551, WebSocket/XMPP 80.
- Lance le game server Reboot sur le PC : port 7777 UDP (hote Reboot).
- Si la version du jeu utilise le CloudStorage servi par Lawin, remplace
  `127.0.0.1` par l'IP du PC dans `CloudStorage/DefaultEngine.ini` (adresse XMPP).
- Cote console, `server_ip` = IP LAN du PC.

## OTA

Le depot GitHub doit contenir :

- branche `main`, fichier `version` :
  ```
  0.2.0
  <sha256 du Alkuone.nro de la release, 64 caracteres hex>
  ```
- une release avec l'asset `Alkuone.nro` (la plus recente est telechargee depuis
  `https://github.com/<ota_repo>/releases/latest/download/Alkuone.nro`).

`ota_repo=owner/repo` dans `config.ini`. Le NRO tourne est remplace par
`Alkuone.nro.part` -> verification magie `NRO0` + SHA-256 -> ancien renomme en
`Alkuone.nro.bak` -> nouveau en place -> `envSetNextLoad` pour redemarrer.

Pour publier une version : `./build.sh`, publie `Alkuone.nro` dans la release
(tag `vX.Y.Z` par exemple), puis mets a jour `version` sur `main` avec le numero
et le hash (`sha256sum Alkuone.nro` sous Git Bash).

## Interface (Aurore / Cadran)

L'interface reproduit le menu d'accueil du launcher Reboot : rail a gauche
(logo "A" + nom Alkuone en en-tete, compte, recherche, sections Jouer / Patchs /
Serveur / Mise a jour OTA / Info, etat reseau), titre de page et cartes a droite,
grande barre "Lancer Fortnite" en bas. Tous les ecrans partagent le meme fond
nuit boreale animé (voiles aurora turquoise / glacier / iris) et des surfaces en
verre givre translucide ; le focus porte un anneau degrade turquoise vers iris.

- Aurore est vendorise dans `third_party/aurore` (fork borealis + look Cadran).
- Systeme visuel et tokens : `DESIGN.md`. Contexte produit : `PRODUCT.md`.
- Vues maison : `source/views.cpp` (`paintAurora`, `paintGlass`, `GlassCard`,
  `AuroraButton`, `NavItem`, `StatusPill`). Ecrans : `source/screen.cpp`.
- Saisie de texte : clavier a l'ecran Aurore (pas de clavier systeme).

## Compiler

Prerequis : devkitPro avec le groupe Switch (`switch-dev`), et les portlibs
Aurore pour la Switch : `switch-glfw`, `switch-glm`, `switch-mesa`, `deko3d`,
`ninja` (paquets devkitPro : `pacman -S switch-glfw switch-glm switch-mesa deko3d ninja`).
Un shell Git Bash suffit pour lancer le script.

```
./build.sh
```

Le script copie le projet dans un dossier temporaire sans espace, configure et
compile avec CMake + Ninja + devkitPro MSYS2 (`-DAURORE_PLATFORM=SWITCH
-DAURORE_GRAPHICS=DEKO3D -DAURORE_WINDOW=GLFW`), puis copie `Alkuone.nro` a la
racine. Le rendu utilise deko3d ; le build complet prend quelques minutes.

## Credits et licences

- Patchs Fortnite NSO : [FortPatcher-NX](https://github.com/YoshiCrystal9/FortPatcher-NX) (MIT), fichiers `.ips` officiels de `all_patches.zip` (release `v20260515-2daa5a5`, generes par leur CI depuis `Patches/*.pchtxt`), licence dans `romfs/licenses/`.
- Patchs exefs `disable_ca_verification` / `nfim_ctest` : [misson20000/exefs_patches](https://github.com/misson20000/exefs_patches) et fork maintenu [UltraMoonTrainer/exefs_patches](https://github.com/UltraMoonTrainer/exefs_patches) (README dans `romfs/licenses/`).
- Arguments de lancement et logique serveur Reboot : [Auties00/Reboot-Launcher](https://github.com/Auties00/Reboot-Launcher) / [Project Reboot 3.0](https://github.com/Milxnor/Project-Reboot-3.0) (BSD-3).
- Interface : [Aurore](https://github.com/boreale-labs/Aurore) (fork de borealis, Apache 2.0) et son look Cadran (GPLv3) — vendorise dans `third_party/aurore`, licences incluses. Un binaire compile avec Cadran est distribue sous GPLv3.
- Launcher Switch de reference : [YoshiCrystal9/FortniteSwitchLatestLauncher](https://github.com/YoshiCrystal9/FortniteSwitchLatestLauncher).

## Avertissements

- Le bypass SSL CA coupe la verification des certificats pour tout le systeme
  (sysmodule `ssl`) tant que le patch est installe. L'OTA verifie un SHA-256,
  mais telecharger des donnees sensibles reste a risque. "Restaurer" retire le patch.
- Utiliser une console moddee avec Atmosphere peut entrainer un ban Nintendo.
  Utilise de preference une emuMMC hors ligne.
- Aucun contournement d'anti-virus.
