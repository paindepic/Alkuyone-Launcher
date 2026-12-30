# Alkuone — plan (Nintendo Switch version of Reboot Launcher)

Status: **v1.3.0** = Switch NRO (libnx + curl, Aurore / Cadran UI in the
Graphite style: solid panels, shadows, Burbank titles, per-section colour
accents, official Fortnite season key art per build cached on the SD card
(`data/images`, none in the binary; small 320×180 images for lists, crisp
1600×900 only on the Play hero and freed on leaving Play), 60 fps shared-clock
motion with page slide/fade, card lift, readable nav focus, busy pulse, spinner
and a Reduced motion setting, controller shortcuts X/Y/L/R, quick-search page
and + quick menu, per-page refresh, parallel LAN port probing, short English
network errors with a next step, clean offline mode (local play works without
Internet), 30 s busy watchdog, on-device PERF telemetry for startup, page open
time, frame time and memory shown on Diagnostics, full offline mode with an SD
cache (shop, locker, game servers; version + date, auto-purge, total size on
Diagnostics), network retry with bounded delays, Self check page with OK / FAIL
and fix actions, 3-step first-run backend wizard, one-button Repair page with
confirmations, log rotation and readable error codes),
English-only interface, explicit account choice at first run and on the Play
page (Epic Games account with QR code sign-in + exchange code on the official
servers, or local account on a private Reboot server with switchable
FortPatcher-NX patches per version; Servers, Backend and Shop tabs are
local-only), universal local layer (saved backend slots with health checks,
local game server detection and Play target, single MCP/API client with tool
discovery, timeouts and API key auth for every backend request), local Shop
(catalog, V-Bucks balance, purchase, locker refresh, clean empty state when the
backend has no catalog), patch installation (Fortnite NSO, SSL CA bypass, NIFM,
Atmosphère hosts, UECommandLine.txt), LAN detection of every backend and game
server (any common port, e.g. 3551, 5595, 8080, 3000, 7777...)), release-driven
self-update (startup background check of the latest GitHub release, Update
available dialog with release notes in clear text, download to `Alkuone.nro.part`,
exact size + `NRO0` magic + SHA-256 check, atomic swap with `.bak` backup,
success message and restart offer; a mismatch replaces nothing and says so),
Backend setup page (3 steps, exact `PC-IP:port` address to use on the Switch plus
the Switch local IP, live connection test, **Use this backend** fills the slot),
What's new page (short notes of the installed version, from the + quick menu and
Info), and the version list marking the installed version and the latest
official build with the approximate build size of each patch set)), daily-use
polish: background health check of every saved backend slot (parallel probes,
3 s timeout, latency shown next to each slot, fastest online slot selected at
startup when Fastest backend is on, never blocking the UI), Key art manager
(background download of missing key art with visible progress, resume after a
Wi-Fi drop, valid files skipped, no duplicates, cache size in MB, Clear cache),
Diagnostics page (launcher and firmware version, SD card space, IP address and
Wi-Fi signal strength, measured average frame time, last network error, one-button
log export to `sdmc:/switch/Alkuone/alkuone-export.txt`), and cleanup of dead
code with all interface text in English.
v0.9.0 adds local player profiles (several accounts saved on the SD card,
quick switch from the Home account chip, create and delete with confirmation,
active profile sent to the backend at launch), local game server control from
the console (state stopped / starting / online / error, Start, Stop, Restart in
one button, port picker, live player count, 2-second background polling) and bot
difficulty presets (browse, readable values, Apply, active marker; the backend
applies the preset at the next match launch).
v1.0.0 adds one-button Play from Home (progress bar with the current step:
profile check, patches if needed, local game server if Start with Play is on,
game launch; Cancel stops the sequence cleanly; a failed step is named with
what to do and the button returns to PLAY; launch request in under 2 seconds
outside downloads), the quick-resume LAST PROFILE card of the last used profile,
salted SHA-256 profile passwords (no plain password on the SD card, full
password asked at launch only when needed, never logged), lighter page
transitions, discreet navigation sounds with an on/off switch in Settings, and
no empty page.
v1.1.0 closes the remaining gaps of the initial goal: the console exposes a
small Local API on the LAN (Settings > Local API, address and on/off switch,
`GET /api/status` with version, active profile, game server state, balance and
catalog, `POST /api/launch` to start a game, HTTP 403 with a clear message when
off), a Players online page lists the backend players with name and state and a
Refresh button, and a Screenshot gallery captures the current screen to the SD
card (`sdmc:/switch/Alkuone/screenshots`), previews captures and deletes them
with confirmation.
v1.2.0 adds comfort and safety: two themes (Graphite dark and Daylight light)
and three text sizes (Normal, Large, Very large) saved in `config.ini` and
applied at startup before the first frame, a Backup and restore page (one dated
file on the SD card holding config.ini, profiles.json and the caches; list of
backups, restore with a confirmation that lists what is replaced, backups from a
newer version refused), a three-line first-run welcome page with Skip shown
once, a Self check that marks network checks SKIPPED instead of FAIL when no
backend answers, worker-thread cache stats and diagnostics export, and no cut
text even at Very large.
v1.3.0 adds Fortnite build detection: a network scan reads the Fortnite version
served by each backend (health, game servers API, game server status or
`/fortnite/api/version`) and shows it as a gold pill on the server card, in the
scan log and in the connection test; LAN-only game servers take the build of
their backend and a scan immediately fetches the backend's game servers.
The backend and the game server still run on the PC for now (relay
`pc/reboot-lan-proxy.py` for port 443 -> backend port, e.g. `--backend-port 5595`).

## 1. What Reboot does today (Windows)

| Component | Current | Role |
|---|---|---|
| GUI/CLI launcher | Flutter/Dart (`gui/`, `cli/`, `common/`) | Downloads builds, launches the game, manages accounts |
| Auth/matchmaking backend | Embedded Lawin backend (Node.js) | Auth, profiles, matchmaking, XMPP (port 3551 HTTP, 80 WS), MCP |
| Game server | `Reboot.dll` (x64, S3-S15) injected into Fortnite | Server logic inside the game process, port 7777 UDP |
| Other injected DLLs | console, auth (SSL pinning bypass), memory leak | Bypass the protections |
| Host | 2 Fortnite instances: one headless = server, the other = client | + UPnP for the port |

## 2. What "everything on the console" implies

Four components to port to Switch (ARM64, Horizon OS, Atmosphère):

1. **UI**: NRO. No Flutter on Switch -> C++ with libnx + Aurore / Cadran (done in v0.2.0).
2. **Backend**: Node.js does not run on Switch -> rewrite the useful endpoints in C++
   (HTTP 443 TLS, WebSocket 80, XMPP). Base: SQLite or JSON files on the SD card (no MongoDB).
3. **Game server**: `Reboot.dll` is x64/Windows. The Switch game is an ARM64 NSO.
   -> port the logic to ARM64 and inject it through an NSO patch (exefs_patches)
   or a sysmodule. This is the heaviest part (~70% of the effort).
4. **Game launch**: `appletRequestLaunchApplication(010025400AECE000)` + writing
   `UECommandLine.txt` (done), FortPatcher-NX NSO patches (done), SSL bypass via
   `disable_ca_verification` on the ssl sysmodule (done), Atmosphère hosts (done).

## 3. Key constraints

- **Only one game instance at a time** on a Switch. Reboot's "headless server + client"
  mode is impossible on a single console.
  - Solo/local: server **in the same process** as the client (listen server + bots).
  - LAN: console A hosts (headless), console B plays (the game must be joined by IP).
- **RAM**: 4 GB, ~3 GB usable.
- **Versions**: Fortnite Switch exists from 4.3 to 40.x; Reboot targets S3-S15 (S20+ unstable).
  The bundled patches cover 4.3 to 40.x; Reboot builds go from 1.7.2 to 30.10.
- **DNS**: Atmosphère `dns.mitm` redirects domains via `/atmosphere/hosts/*.txt`
  (the hosts file does not change the port: the game uses 443/80).
- **Licenses**: Reboot = BSD-3, FortPatcher-NX = MIT, exefs_patches = see README.

## 4. Decisions to make

1. Target Fortnite Switch version for porting the game server (e.g. 10.40).
2. Solo only, or LAN multi-console too?
3. C++ backend: written from scratch or based on LawinServer / the Syndicate backend?
4. Real Epic auth (Device Auth) or local accounts only? *(v0.2.2: both — Epic device auth
exchange code for the official servers, local Reboot account for the private server.)*

## 5. Phases

- **P0 — Proof of feasibility**: NRO + patches + hosts + PC relay. *(v0.2.0: code and UI done,
  not yet tested on console.)*
- **P1 — Native backend**: port the useful endpoints to C++ (auth, profiles, matchmaking,
  XMPP), TLS 443, SQLite storage. Test on PC, then Switch build.
- **P2 — Launcher + UI**: already in place, to be extended (accounts, profiles).
- **P3 — Game server in the process**: port the core of Reboot (world, players, weapons,
  bots) to ARM64, injected through an NSO patch / sysmodule. Start with a "warm-up + bots" mode.
- **P4 — Console integration**: everything in a single NRO + service, memory testing, LAN mode.
- **P5 — Finishing**: multiple versions, settings.

## 6. Risks

- P3 (ARM64 port of the game server) = 70% of the effort. The Switch SDK/offsets differ from Windows.
- SSL bypass on Switch: goes through the `ssl` sysmodule (not the game's NSO); to be confirmed
  on console that Fortnite really uses this service for its HTTPS requests.
- Memory on a single console in "everything in the process" mode.
- The CA bypass disables TLS verification for the whole system (documented in the README).
