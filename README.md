# Alkuone

<p align="center"><img src="icon.jpg" alt="Alkuone icon" width="128"></p>

> **Work in progress — still in development. Nothing here is guaranteed to work.**

**Goal:** A universal launcher to play Fortnite on every version, on a modded console.

Nintendo Switch version of the Reboot launcher (project **Alkuone**). Version 0.2.1:
libnx + libcurl NRO, **Aurore / Cadran** graphical interface (frosted glass on an
aurora background, navigation rail, cards, logo and name in the header), installation
of patches that redirect Fortnite Switch to a local Reboot server, and over-the-air
updates.

The backend and the game server still run on the PC (see below). Porting the backend
and the game server into the console is the next step of the plan (`PLAN.md`).

## What Alkuone does

| Feature | Detail |
|---|---|
| Fortnite NSO patches | Copies as-is the 120 official `.ips` files from the FortPatcher-NX release (`all_patches.zip`, tag `v20260515-2daa5a5`), for every version from 4.3.0 to 40.40. Enables NIFM and the PC save name. |
| SSL CA bypass | Installs the exefs patches of the `ssl` sysmodule (`disable_ca_verification`) that turn off certificate verification. |
| NIFM patch | Installs `nfim_ctest` (skips the network connection test). |
| Redirection | Adds a block to `/atmosphere/hosts/*.txt`: `*.epicgames.com`, `*.epicgames.dev`, `*.fortnite.com`, `*.unrealengine.com` -> server IP. |
| Command line | Writes `sdmc:/atmosphere/contents/010025400AECE000/romfs/UECommandLine.txt` with the Reboot auth arguments (`AUTH_TYPE=epic`, `AUTH_LOGIN`, `AUTH_PASSWORD`). Backs up the original. |
| Launch | `appletRequestLaunchApplication(010025400AECE000)`. |
| OTA | At startup, checks `version` on GitHub, shows a notification when a new version is available, downloads `Alkuone.nro` from the latest release, verifies the SHA-256, replaces the NRO and restarts via `envSetNextLoad`. |
| Restore | Removes the patches, removes the hosts block and puts the original `UECommandLine.txt` back. |

## Files on the SD card

```
/switch/Alkuone/Alkuone.nro          the application (NRO)
/switch/Alkuone/config.ini           configuration (created on first launch)
/switch/Alkuone/UECommandLine.orig   backup of the original command line
/atmosphere/hosts/default.txt        "# >>> Alkuone" block added by the application
/atmosphere/exefs_patches/alkuone_fortnite/                    Fortnite NSO patches
/atmosphere/exefs_patches/alkuone_disable_ca_verification/     SSL bypass (ssl sysmodule)
/atmosphere/exefs_patches/alkuone_nfim_ctest/                  NIFM test bypass
/atmosphere/contents/010025400AECE000/romfs/UECommandLine.txt  game command line
```

Everything can be regenerated: the "Restore original state" menu removes the patches.

## Configuration (`config.ini`)

```ini
server_ip=192.168.1.50     # IPv4 of the PC that hosts the Reboot server (or 127.0.0.1 later)
username=Player            # AUTH_LOGIN (if password is empty -> Player@projectreboot.dev)
password=Rebooted          # AUTH_PASSWORD (empty -> Rebooted)
ota_repo=paindepic/Alkuyone-Launcher  # GitHub repository of the Alkuone releases (default)
auto_update_check=true     # automatic OTA check and update at startup
```

Can be edited on the console (Server page) or on a PC.

## Usage

1. Copy `Alkuone.nro` to `sdcard:/switch/Alkuone/Alkuone.nro`.
2. Atmosphère must have its `loader` (normal case with hekate/Atmosphère).
3. Launch Alkuone (preferably in full memory mode: hold `R` while starting hbmenu).
4. Server page: set the PC IP and the OTA repository if needed.
5. Patches page (or the "Fortnite version" card on the Play page): "Install / update patches".
6. Restart the console (Atmosphère reads the NSO patches and the hosts file at startup).
7. Play page: "Launch Fortnite".

The game then connects to the Reboot server on the PC.

## PC side: local Reboot server

Epic domains are redirected to the PC IP, but Fortnite uses HTTPS (port 443) while
LawinServer listens on HTTP on 3551. `pc/reboot-lan-proxy.py` bridges the two
(TLS 443 -> 3551, WebSocket -> port 80):

```
openssl req -x509 -newkey rsa:2048 -nodes -keyout key.pem -out cert.pem -days 3650 -subj "/CN=alkuone"
python pc/reboot-lan-proxy.py --cert cert.pem --key key.pem
```

- Allow port 443 (and 80/3551/7777 UDP) in the Windows firewall.
- Start the Reboot backend (LawinServer) on the PC: port 3551, WebSocket/XMPP 80.
- Start the Reboot game server on the PC: port 7777 UDP (Reboot host).
- If the game version uses CloudStorage served by Lawin, replace `127.0.0.1` with the PC IP in `CloudStorage/DefaultEngine.ini` (XMPP address).
- On the console, `server_ip` = the LAN IP of the PC.

## OTA

The GitHub repository must contain:

- the `main` branch, file `version`:
  ```
  0.2.1
  <sha256 of the release Alkuone.nro, 64 hex characters>
  ```
- a release with the asset `Alkuone.nro` (the most recent one is downloaded from
  `https://github.com/<ota_repo>/releases/latest/download/Alkuone.nro`).

The OTA repository defaults to `paindepic/Alkuyone-Launcher` (`ota_repo` in
`config.ini`). With `auto_update_check=true`, the launcher checks GitHub at each
start. If a newer version is available, it shows a notification, downloads and
installs the update automatically, then restarts. The running NRO is replaced by
`Alkuone.nro.part` -> magic check `NRO0` + SHA-256 -> old file renamed to
`Alkuone.nro.bak` -> new file in place -> `envSetNextLoad` to restart. The OTA
page also has manual Check / Install / Restart buttons.

To publish a version: run `./build.sh`, publish `Alkuone.nro` in the release
(tag `vX.Y.Z` for example), then update `version` on `main` with the number
and the hash (`sha256sum Alkuone.nro` in Git Bash).

## Interface (Aurore / Cadran)

The interface reproduces the home menu of the Reboot launcher: left rail
("A" logo + Alkuone name in the header, account, search, Play / Patches /
Server / OTA update / Info sections, network status), page title and cards on
the right, big "Launch Fortnite" button at the bottom. All screens share the
same animated polar night background (turquoise / glacier / iris aurora veils)
and frosted glass translucent surfaces; focus has a turquoise-to-iris gradient
ring.

- Aurore is vendored in `third_party/aurore` (borealis fork + Cadran look).
- Visual system and tokens: `DESIGN.md`. Product context: `PRODUCT.md`.
- Home-made views: `source/views.cpp` (`paintAurora`, `paintGlass`, `GlassCard`,
  `AuroraButton`, `NavItem`, `StatusPill`). Screens: `source/screen.cpp`.
- Text input: on-screen Aurore keyboard (no system keyboard).

## Build

Prerequisites: devkitPro with the Switch group (`switch-dev`), and the Aurore
portlibs for Switch: `switch-glfw`, `switch-glm`, `switch-mesa`, `deko3d`,
`ninja` (devkitPro packages: `pacman -S switch-glfw switch-glm switch-mesa deko3d ninja`).
A Git Bash shell is enough to run the script.

```
./build.sh
```

The script copies the project to a temporary folder without spaces, configures and
builds with CMake + Ninja + devkitPro MSYS2 (`-DAURORE_PLATFORM=SWITCH
-DAURORE_GRAPHICS=DEKO3D -DAURORE_WINDOW=GLFW`), then copies `Alkuone.nro` to the
root. Rendering uses deko3d; the full build takes a few minutes.

## Credits and licenses

- Fortnite NSO patches: [FortPatcher-NX](https://github.com/YoshiCrystal9/FortPatcher-NX) (MIT), official `.ips` files from `all_patches.zip` (release `v20260515-2daa5a5`, generated by their CI from `Patches/*.pchtxt`), license in `romfs/licenses/`.
- `disable_ca_verification` / `nfim_ctest` exefs patches: [misson20000/exefs_patches](https://github.com/misson20000/exefs_patches) and maintained fork [UltraMoonTrainer/exefs_patches](https://github.com/UltraMoonTrainer/exefs_patches) (README in `romfs/licenses/`).
- Launch arguments and Reboot server logic: [Auties00/Reboot-Launcher](https://github.com/Auties00/Reboot-Launcher) / [Project Reboot 3.0](https://github.com/Milxnor/Project-Reboot-3.0) (BSD-3).
- Interface: [Aurore](https://github.com/boreale-labs/Aurore) (borealis fork, Apache 2.0) and its Cadran look (GPLv3) — vendored in `third_party/aurore`, licenses included. A binary built with Cadran is distributed under GPLv3.
- Reference Switch launcher: [YoshiCrystal9/FortniteSwitchLatestLauncher](https://github.com/YoshiCrystal9/FortniteSwitchLatestLauncher).

## Warnings

- The SSL CA bypass turns off certificate verification for the whole system
  (ssl sysmodule) while the patch is installed. OTA verifies a SHA-256, but
  downloading sensitive data is still risky. "Restore" removes the patch.
- Using a modded console with Atmosphère can lead to a Nintendo ban. Prefer an
  offline emuMMC.
- No anti-virus evasion.
