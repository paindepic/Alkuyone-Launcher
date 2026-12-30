# Alkuone — product

**What.** Nintendo Switch homebrew (NRO) that launches Fortnite Switch with
one of two account types, chosen at first run and switchable on the Play page:
Epic Games account on the official servers (QR code or link sign-in, device
auth, exchange code command line; Servers, Backend and Shop hidden) or local
account on a private Reboot server (FortPatcher-NX NSO patches switchable per
version, SSL CA bypass, NIFM patch, Atmosphère hosts redirection, UE command
line; backend slots with health, local game servers with Play target, unified
MCP/API layer, local Shop with V-Bucks balance, purchase and locker). Everything
works locally without any external service. Self-update from the latest GitHub
release (release notes, size and SHA-256 check, atomic NRO swap, restart
offer), a 3-step Backend setup page (exact Switch address, live test, one-press
slot fill), a What's new page, a Key art manager (background download with
progress, resume after a Wi-Fi drop, cache size in MB, clear) and a Diagnostics
page (versions, firmware, SD space, IP and signal, SD cache size, startup and
page open times, memory at rest, average frame time, last network error, log
export). Fully usable offline: the SD cache (`sdmc:/switch/Alkuone/cache`, with
version and date, auto-purged when old or oversized) keeps the last known shop,
locker and game servers, shown with an Offline, showing cached data banner and
their update date. Every request has a maximum delay and GET requests retry once.
Backend slots are checked in the background at startup and the fastest online
slot is selected when Fastest backend is on. A Self check page runs 11 checks
(SD card write, key art, backend routes, clock, config, GitHub, free space) and
shows OK or FAIL with what to do; a Repair page resets the configuration,
downloads missing key art and clears caches in one button, with confirmation;
a 3-step wizard connects the backend on first run when no slot is saved. The
log is rotated (2 files, 256 KB max) and failures carry readable codes. Local
player profiles keep several accounts on the SD card with avatar and basic
stats, switch in one press from the Home account chip, are created and deleted
with confirmation, and the active one is the account the backend uses at
launch. A Game server page drives the local game server from the console
(state stopped / starting / online / error, Start, Stop, Restart, port picker,
players connected, state polled every 2 seconds in the background) and a Bot
presets page lists the backend difficulty presets with readable values, applies
one and marks the active one for the next match launch. One press on PLAY runs
the whole launch sequence from Home with a progress bar naming the current step
(profile check, patches if needed, local game server if Start with Play is on,
game launch), a Cancel button that stops it cleanly and a failure card that
names the failed step and what to do; the LAST PROFILE card of the last used
profile stays on Play with a Play again button. Profiles store only a salted
SHA-256 password hash, never a plain password on the SD card; a custom password
is asked at launch only when needed, stays in RAM and is never logged. Page
transitions are light and discreet navigation sounds can be switched off in
Settings. The console exposes a small Local API on the local network
(Settings > Local API, on/off and address shown): another device reads the
console state (version, active profile, game server state, balance, catalog)
with GET /api/status and starts a game with POST /api/launch; when disabled,
every request answers HTTP 403 with a clear message. A Players online page
lists the backend players with name and state and a Refresh button, and a
Screenshot gallery captures the current screen to the SD card, shows a
preview and deletes captures with confirmation. Settings offers two themes
(Graphite dark and Daylight light) and three text sizes (Normal, Large, Very
large) saved in config.ini and applied at startup without a flash; a Backup and
restore page exports config, profiles and caches in one dated file on the SD
card, lists backups and restores one after a confirmation that names what is
replaced, refusing a backup from a newer version; a short welcome page with
Skip shows once on a fresh install; Self check marks network checks SKIPPED
instead of FAIL when no backend is reachable. The interface is English-only.

**For whom.** Players with a Switch running Atmosphère (offline emuMMC
preferred) and a PC that hosts the Reboot server. The console is plugged into
the TV or held in the hands; the controller is the only input, and the console
is often used in the dark.

**Surface.** "Operate" application in the Graphite style (pro Epic Games
Launcher inspiration): rail with emblem + wordmark, profile, search and seven
sections on the left; opaque panels with drop shadows; Fortnite (Burbank) page
titles, a section colour accent bar and a gold PLAY button. Each build carries
its official Fortnite season key art (blurred, darkened, faded to black, season
title over it), downloaded once into the SD-card cache `data/images` — never
part of the NRO — with a clean gradient fallback offline. Pages: Play (hero on
the active season key art, account type switch, backend / Epic account,
colour-coded status strip, recent activity), Servers and Backend (local account
only; game servers and backend slots/MCP tools), Shop (local account only;
catalog, V-Bucks, purchases, locker), Backend setup (local account only; 3
steps, exact Switch address, live test, Use this backend), Logs, Info, Settings
(with Theme, Text size, Backup and restore, Reduced motion), Game options, Patches & proxy, OTA update (release notes,
Update available dialog, Restart), Profile, Epic Games account (sign-in link,
code and QR code), Fortnite version (season cards with key art and version
chips marked Installed / Latest with their approximate size), plus a
quick-search page (Y) listing every page and key action, filtered in Epic mode,
a What's new page with the short notes of the installed version, a Key art
manager page (from Profile, quick menu, search) and a Diagnostics page (from
Info, quick menu, search). Motion stays light and optional: short page
slide/fade, card lift, busy pulse and spinner, reduced motion cuts all of it.
X runs the page's context action, L/R move between sections (skipping hidden
ones) and focus lands on the main control; B goes back; + opens a quick menu
(account switch, network scan, Backend setup, check for updates, What's new,
Diagnostics, Key art manager, Settings, Reduced motion, restart, quit). Network failures show one short English sentence with a next step and
the launcher stays usable offline: local play works without Internet.

**Product truth.** The only real actions: install/restore the patches, change
the configuration (`config.ini`), check/install an OTA update, launch Fortnite.
No game data is modified.

**Constraints.** 1280×720 logical (1080p dock scaled by Aurore), no mouse or
physical keyboard, input through an on-screen keyboard (Aurore IME), Aurore +
Cadran library (GPLv3) required for the UI.
