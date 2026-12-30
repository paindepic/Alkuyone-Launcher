<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="resources/img/alkuone_wordmark.png">
    <img src="resources/img/alkuone_wordmark_dark.png" alt="Alkuone" width="300">
  </picture>
</p>

<p align="center">
  <a href="https://github.com/paindepic/Alkuyone-Launcher/releases/latest"><img src="https://img.shields.io/github/v/release/paindepic/Alkuyone-Launcher?style=flat-square&label=release" alt="Latest release"></a>
  <img src="https://img.shields.io/badge/platform-Nintendo%20Switch-e60012?style=flat-square" alt="Platform: Nintendo Switch">
  <a href="LICENSE"><img src="https://img.shields.io/github/license/paindepic/Alkuyone-Launcher?style=flat-square" alt="License: GPL-3.0"></a>
</p>

<p align="center"><b>Fortnite launcher for the Nintendo Switch.</b> Every version, on official Epic Games servers or on your own local Reboot server.</p>

![Fortnite Season X key art](assets/keyart/ch1_s10.jpg)

> Work in progress: still in development, nothing is guaranteed to work yet.

## Overview

Alkuone is a homebrew NRO for modded Nintendo Switch consoles. It launches
Fortnite from the console and prepares everything the game needs: patches,
command line, hosts redirection, profiles and server settings. No Fortnite
executable or game data archive is included.

| Account type | What you get |
|---|---|
| **Epic Games account** | Current Fortnite on the official servers. QR code or link sign-in, device auth stored on the SD card, fresh exchange code written to `UECommandLine.txt` at each launch. |
| **Local account** | Any supported version (4.3.0 to 40.40, 123 versions) on a Reboot backend running on your PC: FortPatcher-NX patches, SSL/NIFM patches, hosts redirection, local profiles, backend slots, game server control, shop. |

```
Epic mode    Switch  ── Internet ──▶  Epic Games
Local mode   Switch  ── LAN ──▶  PC (Reboot backend + game server)
```

## Features

- **One-button Play** — checks the profile, installs missing patches, starts the
  game server when asked, then launches Fortnite. Cancel stops at the next
  checkpoint; a failure card names the step and the fix.
- **Quick resume** — the last profile stays on the Play page with a *Play
  again* button.
- **Versions and patches** — 123 Fortnite versions (4.3.0 to 40.40) mapped to
  FortPatcher-NX IPS patches, installed per version or all at once.
- **Local servers** — LAN scan for backends and game servers on any common
  port, up to 16 backend slots with health checks and latency, fastest slot
  selected at startup, game server start / stop / restart, bot presets.
- **Shop and locker** — catalog, V-Bucks balance, purchase and locker refresh
  from the backend.
- **Profiles** — several local accounts on the SD card with avatars and stats;
  passwords are stored as salted SHA-256 hashes, never in plain text and never
  logged.
- **Local API** — the console exposes a small HTTP API on the LAN (status,
  launch) for another device.
- **Interface** — Aurore / Cadran UI in Graphite (dark) or Daylight (light),
  three text sizes, reduced motion, quiet navigation sounds, full controller
  navigation, quick search and a **+** quick menu.
- **Key art** — official season key art downloaded to the SD cache, blurred
  backdrops and crossfades.
- **Offline** — opens and plays local without Internet, over cached data.
- **Maintenance** — self check, repair, backup and restore, diagnostics, log
  export and OTA updates from GitHub releases.

## Quick start

1. Download `Alkuone.nro` from [Releases](https://github.com/paindepic/Alkuyone-Launcher/releases/latest)
   and copy it to `sdmc:/switch/Alkuone/Alkuone.nro`.
2. Launch it from hbmenu. Full memory mode is recommended: hold `R` while
   starting hbmenu.
3. Pick the account type on the first-run screen.

**Local account.** Start a Reboot backend on the PC, open **Servers** or
**Backend** and scan the network; pick the Fortnite version under
**Play > Game options**, press **Install patches & proxy**, restart the
console, then **PLAY**.

**Epic Games account.** Open **Epic Games account**, press **Sign in with
Epic**, scan the QR code or open the link and validate the code. Then press
**Prepare Epic mode** and **PLAY**. Servers, Backend and Shop are hidden in
this mode.

Controller: **A** select, **B** back, **X** page action, **Y** quick search,
**L/R** sections, **+** quick menu.

## Build

Needs devkitPro with the Switch toolchain and the Aurore portlibs
(`switch-dev`, `switch-glfw`, `switch-glm`, `switch-mesa`, `deko3d`, `ninja`).
Git Bash is enough to run the script.

```sh
./build.sh
```

The script copies the project to a temporary folder without spaces, builds
with CMake + Ninja (`-DAURORE_PLATFORM=SWITCH -DAURORE_GRAPHICS=DEKO3D
-DAURORE_WINDOW=GLFW`) and copies `Alkuone.nro` to the repository root.
Rendering uses deko3d; the full build takes a few minutes.

To publish a version: build, create a GitHub release with tag `vX.Y.Z` (not a
prerelease) and attach `Alkuone.nro`, then update `version` on `main` with the
number and the NRO SHA-256.

## Repository layout

| Path | Contents |
|---|---|
| `source/` | Launcher: screens `screen.cpp`, views `views.cpp`, key art cache `artwork.cpp`, MCP/API layer `mcp.cpp`, Local API server, sound, logger |
| `third_party/aurore/` | Vendored Aurore UI framework (borealis fork with the Cadran look) and NanoVG |
| `romfs/` | Embedded patches and licenses: FortPatcher-NX IPS files, exefs patches, version mapping |
| `resources/` | Fonts, images, wordmark, lobby backdrops |
| `assets/keyart/` | Season key art masters downloaded to the SD card by the launcher |
| `pc/` | `reboot-lan-proxy.py`, TLS 443 to backend bridge for the PC side |
| `build.sh` | CMake + Ninja build script for the NRO |

## Documentation

- [REFERENCE.md](REFERENCE.md) — SD card files, log codes, `config.ini`, PC-side server setup, backend and console API contracts, OTA, performance lines
- [CHANGELOG.md](CHANGELOG.md) — release history
- [DESIGN.md](DESIGN.md) — visual system and tokens
- [PRODUCT.md](PRODUCT.md) — product context
- [PLAN.md](PLAN.md) — roadmap

## Credits

- Fortnite NSO patches: [FortPatcher-NX](https://github.com/YoshiCrystal9/FortPatcher-NX) (MIT).
- Exefs patches (`disable_ca_verification`, `nfim_ctest`): [misson20000/exefs_patches](https://github.com/misson20000/exefs_patches) and [UltraMoonTrainer/exefs_patches](https://github.com/UltraMoonTrainer/exefs_patches).
- Launch arguments and Reboot server logic: [Auties00/Reboot-Launcher](https://github.com/Auties00/Reboot-Launcher), [Project Reboot 3.0](https://github.com/Milxnor/Project-Reboot-3.0) (BSD-3).
- Epic login flow (device auth, exchange code, launch arguments): [FortniteSwitchLatestLauncher](https://github.com/YoshiCrystal9/FortniteSwitchLatestLauncher) (release 1.0.3).
- Interface: [Aurore](https://github.com/boreale-labs/Aurore) (borealis fork, Apache 2.0) and its Cadran look (GPLv3), vendored in `third_party/aurore` with their licenses.
- Version to IPS mapping (`romfs/patches_versions.txt`): generated from the `@nsobid` build IDs of the FortPatcher-NX `Patches/*.pchtxt` files.

## License

GPL-3.0. A binary built with the Cadran look is distributed under GPLv3.

## Disclaimer

- The SSL CA bypass turns off certificate verification for the whole system
  (ssl sysmodule) while the patch is installed. OTA checks a SHA-256, but
  downloading sensitive data stays risky. **Restore** removes the patch.
- A modded console with Atmosphère can lead to a Nintendo ban. Prefer an
  offline emuMMC.
- No anti-virus evasion.
