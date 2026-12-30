# Alkuone — product

**What.** Nintendo Switch homebrew (NRO) that launches Fortnite Switch with
one of two account types, chosen at first run and switchable on the Play page:
Epic Games account on the official servers (QR code or link sign-in, device
auth, exchange code command line; Servers, Backend and Shop hidden) or local
account on a private Reboot server (FortPatcher-NX NSO patches switchable per
version, SSL CA bypass, NIFM patch, Atmosphère hosts redirection, UE command
line; backend slots with health, local game servers with Play target, unified
MCP/API layer, local Shop with V-Bucks balance, purchase and locker). Everything
works locally without any external service. OTA updates through GitHub. The
interface is English-only.

**For whom.** Players with a Switch running Atmosphère (offline emuMMC
preferred) and a PC that hosts the Reboot server. The console is plugged into
the TV or held in the hands; the controller is the only input, and the console
is often used in the dark.

**Surface.** "Operate" application in the Graphite style (pro Epic Games
Launcher inspiration): rail with emblem + wordmark, profile, search and six
sections on the left; opaque panels with drop shadows; Fortnite (Burbank) page
titles, a section colour accent bar and a gold PLAY button. Each build carries
its official Fortnite season key art (blurred, darkened, faded to black, season
title over it), downloaded once into the SD-card cache `data/images` — never
part of the NRO — with a clean gradient fallback offline. Pages: Play (hero on
the active season key art, account type switch, backend / Epic account,
colour-coded status strip, recent activity), Servers and Backend (local account
only; game servers and backend slots/MCP tools), Shop (local account only;
catalog, V-Bucks, purchases, locker), Logs, Info, Settings (with Reduced
motion), Game options, Patches & proxy, OTA update, Profile, Epic Games account
(sign-in link, code and QR code), Fortnite version (season cards with key art
and version chips), plus a quick-search page (Y) listing every page and key
action, filtered in Epic mode. Motion stays light and optional: short page
slide/fade, card lift, busy pulse and spinner, reduced motion cuts all of it.
X runs the page's context action, L/R move between sections (skipping hidden
ones) and focus lands on the main control; B goes back; + opens a quick menu
(account switch, network scan, updates, Settings, Reduced motion, restart,
quit). Network failures show one short English sentence with a next step and
the launcher stays usable offline: local play works without Internet.

**Product truth.** The only real actions: install/restore the patches, change
the configuration (`config.ini`), check/install an OTA update, launch Fortnite.
No game data is modified.

**Constraints.** 1280×720 logical (1080p dock scaled by Aurore), no mouse or
physical keyboard, input through an on-screen keyboard (Aurore IME), Aurore +
Cadran library (GPLv3) required for the UI.
