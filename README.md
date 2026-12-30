# Alkuone

<p align="center"><img src="icon.jpg" alt="Alkuone icon" width="128"></p>

> **Work in progress — still in development. Nothing here is guaranteed to work.**

**Goal:** A universal launcher to play Fortnite on every version, on a modded console.

Nintendo Switch version of the Reboot launcher (project **Alkuone**). Version 1.2.0:
libnx + libcurl NRO, **Aurore / Cadran** graphical interface in the **Graphite**
style (solid dark panels with drop shadows, Fortnite titles in Burbank, gold PLAY
button, Alkuone emblem, per-section colour accents), official Fortnite season key
art per build downloaded once into the SD cache, 60 fps motion with a Reduced
motion setting, English-only interface, controller shortcuts, quick search and a
**+** quick menu on every screen. Network calls fail with one short English
message and a next step; a full offline mode keeps the launcher usable and local
play works without Internet. On-device performance telemetry (startup, page open
time, frame time, memory) is written to `alkuone.log` and shown on Diagnostics. The launcher is
universal for local servers: saved backend slots with health checks, local game
server detection and selection, a single MCP/API layer for every backend request,
and a local Shop (catalog, V-Bucks balance, purchase, locker refresh). Version 1.0.0
adds one-button Play (progress bar, current step, Cancel, clear failure card), the
quick-resume card of the last profile on Home, salted-hash profile passwords
(no plain password on the SD card, asked at launch only when needed, never
logged), lighter page transitions and discreet navigation sounds with an on/off
switch in Settings. Version 1.1.0 adds a Local API exposed by the console on
the local network (state and launch, on/off in Settings), a Players & friends
page (players online on the backend with name and state, Refresh button) and a
screenshot gallery (capture, preview, save on the SD card, delete with
confirmation). Version 1.2.0 adds two themes (Graphite dark and Daylight light)
and three text sizes (Normal, Large, Very large) saved in `config.ini` and
applied at startup before the first frame, a Backup and restore page (one dated
file on the SD card with config, profiles and caches; listed restore with
confirmation, newer-version backups refused), and a short first-run welcome page
with a Skip button shown once. Self check now marks network checks **SKIPPED**
instead of FAIL when no backend is reachable.

Alkuone has two account types, chosen at first run and switchable on the Play
page or in Settings:

- **Epic Games account** — play current Fortnite online with your Epic Games account
  (QR code or link sign-in, device auth stored on the SD card, one-time exchange code
  written to `UECommandLine.txt`, local redirections removed — same method as
  FortniteSwitchLatestLauncher 1.0.3). In this mode the Servers, Backend and Shop tabs
  are hidden: they only apply to a local server. No purchase is offered with an Epic
  account and no external API key is stored.
- **Local account** — play any supported Fortnite version on a local Reboot
  backend (CoreV2, Retilted, Neonite, LawinServer, Reboot), with **switchable
  FortPatcher-NX patches** per version (4.3.0 to 40.40, 123 versions / 120 IPS files).
  Servers and Backend (local backend and game server) are available in this mode only.

It also detects every backend and game server on the LAN (any known backend port,
not only 3551), guides you through the backend setup in three steps, checks every
saved backend slot in the background (latency, health, fastest slot picked at
startup), manages its key art cache (background download, resume, size in MB,
clear), shows a Diagnostics page (versions, SD space, network, frame time, last
network error, log export), a Self check page (OK / FAIL / SKIPPED for every subsystem,
with the action to fix a real FAIL; network checks are SKIPPED when no backend
is reachable), a Repair page (one-button repair, every deletion confirmed), a
3-step first-run backend wizard, a short welcome page shown once on a fresh
install, two themes and three text sizes, backup and restore, and updates
itself from the latest GitHub release.
Release history: `CHANGELOG.md`.

The backend and the game server still run on the PC (see below). Porting the backend
and the game server into the console is the next step of the plan (`PLAN.md`).

## What Alkuone does

| Feature | Detail |
|---|---|
| Account type | First-run choice, Play page switch and Settings row: **Epic Games account** (current Fortnite, official servers) or **Local account** (local Reboot backend, any version). |
| Epic account | QR code, link and code validated on epicgames.com from a phone or PC, persistent device auth in `epic_auth.txt`, fresh exchange code at each launch, `AUTH_TYPE=exchangecode` + `AuthClient`/`AuthSecret` in `UECommandLine.txt`. Epic mode removes the hosts redirection, SSL CA bypass and NIFM patch and hides the Servers and Backend tabs. |
| Fortnite version / patches | Version picker in Play > Game options: "All versions (auto)" or one precise version (4.3.0 ... 40.40, 123 entries mapped to the official IPS build IDs). Selected version installs only its IPS files; all versions installs all 120 IPS files. Each entry shows the approximate build size, the installed version is marked `Installed` and the newest official build is marked `Latest`. |
| Season key art | Official Fortnite key art for the 31 seasons of the version list (10.40 = Season X by default), never embedded in the NRO: downloaded once at first launch into `sdmc:/switch/Alkuone/data/images` as stable `<season>.jpg` (official 1600×900 key art) and `<season>.bg.jpg` (blurred 320×180 background), read from the SD card afterwards. `.failed` markers stop retries, the pass stops after 3 failed seasons in a row, offline launches skip it, and a tinted gradient replaces a missing image. Lists, backgrounds and version cards use the small 320×180 image (230,400 B each in RAM, decoded lazily on first draw); the crisp 1600×900 key art (5,760,000 B) is loaded only for the Play hero and freed when another page opens. Cards show their key art darkened and faded to black under the season title, with a crossfade between seasons. |
| Motion | One shared frame clock (single clamped delta time, no sleeps): light page transition (18 px slide, 8 px lift and fade in 0.18 s), card hover/focus lift, readable navigation focus, status strip and version pill pulse while a request runs, non-blocking top-bar spinner, animated toasts. **Reduced motion** in Settings (or the **+** quick menu) cuts all of it (`reduce_motion=true` in `config.ini`): page transitions, card lift, key art crossfades, focus tweens snap and the spinner stays still. |
| Navigation sounds | Short, quiet tones generated on the console (no audio files): focus move, select, back and error play through the Switch audio output. **Navigation sounds** in Settings (`sound_enabled=true` in `config.ini`) turns them off and on immediately. If the audio output cannot be opened the launcher stays silent and never fails. |
| One-button Play | A single press on PLAY (or Play again on the resume card) runs the whole sequence with a progress bar and the name of the current step: **Checking profile** (local profile and password, server address), **Patches** (only installed when a patch is missing), **Game server** (only when Start with Play is on, 2 s timeout), **Launching Fortnite**. A **Cancel** button stops the sequence cleanly at the next checkpoint. If a step fails, the card names the step, gives the hint to fix it, the PLAY button returns and a dialog shows the same detail. Epic mode runs Checking profile, Epic sign-in, Launching Fortnite. The launch request is sent in under 2 seconds once patches are ready and the game server is not started. |
| Quick resume | The last used local profile stays on the Play page in a **LAST PROFILE** card with its avatar, name, last played date and time, games launched and a **Play again as <name>** button that switches to that profile and starts the one-button sequence. |
| Local API (console) | Small HTTP API exposed by the console on the local network (default port 8765, `local_api_port`). **Local API** and **API address** rows in Settings show the address (`http://<console-ip>:8765`) and switch the API on or off (`local_api_enabled`). `GET /api/status` returns version, active profile, game server state, V-Bucks balance and shop catalog; `POST /api/launch` starts the Play sequence. When off, every request answers HTTP 403 with a JSON message that says how to turn it on. See the Local API contract below. |
| Players & friends (Local account only) | **Players online** page (quick menu, search, Game server footer): lists the players online on the backend with their name, state (online, in lobby, in match, away, offline), level and platform, with a **Refresh players** button. Clean empty states when no one is online, when the backend does not expose `GET /api/players` (HTTP 404/501) or when the console is offline. |
| Screenshot gallery | **Screenshots** page (quick menu, search): **Capture screenshot** takes a picture of the current screen through the console capture service and saves it as a JPEG in `sdmc:/switch/Alkuone/screenshots` (`alkuone-YYYYMMDD-HHMMSS.jpg`). The list shows thumbnails, date and size; **View** opens a large preview, **Delete** asks for confirmation before removing the file from the SD card. Clear message if the console refuses the capture. |
| Network robustness | Every network failure becomes one short English sentence — `Server not found (DNS)`, `Server not responding (timeout)`, `Connection refused (backend off or wrong port)`, `API key refused`, `Backend error (HTTP 5xx)`, `No connection` — shown with a useful next step. Every request has a maximum delay (connect ≤ 3 s, whole request 4–6 s; downloads capped at 300 s and aborted after 30 s without progress) and GET requests retry once on a transient failure (curl error, HTTP 5xx) after 250 ms. Requests always run in a worker thread, a watchdog clears any stuck probe after 30 s, and errors in the main loop or worker threads are caught so a network failure never closes the launcher. |
| Offline mode | With Wi-Fi off the launcher opens normally and stays usable: cached key art, the last known shop and locker (`Offline, showing cached data` banner with the update date), cached game servers, local patches and PLAY still work; the Play page reads `Offline · ready to play` / `No Internet · local play still works`, the sidebar shows `Offline mode`, and network actions answer immediately with what to do instead of waiting on a request. No empty page, no endless spinner; cached data refreshes in the background when the network returns. Epic mode explains that it needs Internet and points to the local account for offline play. |
| SD cache | `sdmc:/switch/Alkuone/cache` holds `shop.json` and `servers.json`, each with the cache format version, the app version and the update date. Purged automatically when a file is from another version, older than 7 days or when the folder exceeds 512 KB (oldest first). Total cache size is shown on Diagnostics. |
| Quick menu (+) | **+** opens a controller sheet on every screen: Switch account type, Scan the network, Backend setup, Player profiles, Game server, Bot presets and Players online (local mode), Screenshots, Backup & restore, Check for updates, What's new, Diagnostics, Key art manager, Settings, Reduced motion switch, Restart Alkuone, Quit Alkuone. A runs, B closes. |
| Performance telemetry | `PERF` lines in `sdmc:/switch/Alkuone/alkuone.log` (file only, not the Logs page): startup to first frame and to the interactive UI (`PERF startup`), startup stages (`PERF stage`), page open time last / max (`PERF page`), frame interval windows (average / p95 / max over 300 rendered frames), and memory (heap + key art textures) at startup, when the Play hero key art is loaded, when it is released, and as the small key arts load. The Diagnostics page shows the average frame time of the last 120 rendered frames. The Versions page (31 season cards, 123 version buttons) is built on first open and season key arts decode on first draw, keeping startup short. |
| Backend & game server detection (Local account only) | Scans the /24 LAN, 127.0.0.1 and the configured IP on all common backend ports (3551, 5595, 8080, 3000, 8000, 5000, 8081, 8443, 8888, 9000, 4000, 4567, 5050, 50000, 80, 443...) and game server ports (7777, 7778, 7779, 5595...). The configured IP is always probed on every candidate port even behind a firewall. The best backend is auto-selected and its real HTTP port/WS port saved; every HTTP backend found fills the backend slots. **Fortnite build detection**: each detected backend's Fortnite version is read from `GET /api/health` (`fortniteVersion`, `fortniteBuild`, `gameVersion`, `builds`...), `GET /api/game-servers`, `GET /api/game-server/status` or the Lawin / Reboot route `GET /fortnite/api/version` (`version`, `branch`), then shown as a `Fortnite 10.40` pill on the server card, in the scan log / detail line and in the connection test (`Fortnite build: 10.40`). Build strings are normalized (`Release-10.40-CL-9380822` → `10.40`); a lone build number (`444`) is ignored. A scan that finds a backend also fetches its game servers right away. |
| Backend slots | Add up to 16 slots (name, URL/IP or host, port, API key, notes). Switch active slot with Use, mark one with Set default, test health (online/offline, version, latency, MCP tool count), remove slots. Slots are saved in `config.ini`. At startup every saved slot is probed in the background (parallel, 3 s timeout, UI never blocked) and its latency is shown next to it. With **Fastest backend** on (Settings, `auto_select_fastest=true`), the fastest online slot is selected at startup. |
| Key art manager | Profile > Key art manager (also in the **+** quick menu and search): shows the cache size in MB and the number of cached seasons, downloads missing key art in the background with a visible progress bar, skips files already cached and valid (no duplicates), resumes by itself after a Wi-Fi drop (also when Wi-Fi returns after an offline pass) and clears the cache in one button. |
| Themes and text sizes | Settings > **Theme** switches between **Graphite** (dark) and **Daylight** (light, same layout and accents, dark wordmark) and Settings > **Text size** switches between **Normal**, **Large** and **Very large** (1.0x / 1.25x / 1.5x) for reading on a TV. Both are saved in `config.ini` (`theme=dark\|light`, `text_size=normal\|large\|xlarge`) and applied at startup before the first view exists, so the first frame already uses the saved choice (no flash). Changing either one saves, applies everywhere (pages, dialogs, custom painters, wordmark) and rebuilds the current page in place. Rows grow with the text size and single-line labels shrink back to their normal size instead of being cut or ellipsized. |
| Backup and restore | Settings > **Backup and restore** (also in the **+** quick menu and search): **Export backup** writes the configuration, profiles and caches in one dated file `sdmc:/switch/Alkuone/backup/alkuone-backup-YYYYMMDD-HHMMSS.alb` (config.ini, profiles.json, `cache/*.json`, `data/images/*.jpg`); the file header notes the Alkuone version and the list shows date, version, profile / cache / key art counts and size. **Restore** asks for confirmation with the exact list of what will be replaced, then replaces config, profiles and caches; everything else (patches, Epic sign-in, Fortnite files, screenshots) is kept. A backup made by a newer Alkuone version is refused with a clear message. Export and restore run on a worker thread. |
| First-run welcome | On a fresh install a short page shows in three lines what Alkuone does (launch Fortnite, private server or Epic account, files stay on the SD card) before the account choice, with **Continue** and **Skip**; the page is stored as seen (`welcome_seen=true`) and never comes back. Existing installs skip it. |
| Self check | Diagnostics > Self check (also in the **+** quick menu and search): **Run self check** runs 11 checks and shows **OK**, **FAIL** or **SKIPPED** for each, with a detail line and, on a real FAIL, a `Do:` line that says what to do: SD card write (write + read back), key art presence and integrity (every season file a complete JPEG), backend contract routes (`GET /api/health`, `/api/shop/catalog`, `/api/shop/balance`, `/api/locker`, `/api/game-servers`), console clock, config file read, GitHub update source access (release list) and minimum free space (100 MB). The Self check works even without a backend: when the backend does not answer (or in Epic mode, offline, or with no OTA repository) the network checks are marked **SKIPPED** (blue pill, info icon) instead of FAIL, the summary shows `N OK · M FAIL · K SKIPPED`, and only a real FAIL opens Repair. Results are logged (`[SELFCHECK] OK`, `FAIL [E-...]`, `SKIP`). |
| Repair | Self check > Repair (also in the **+** quick menu and search): **Repair everything** in one button resets the configuration, clears the SD caches and downloads the missing key art again; the three actions are also available separately (Reset config, Download missing key art, Clear caches). Every deletion asks for confirmation and lists what is removed. Patches, the Epic sign-in and Fortnite files are kept; a configuration reset returns to the first-run setup. |
| First-run wizard | Shown after the account choice only when no backend slot is saved in `config.ini` (fresh install), skipped when a slot is already in place. 3 steps: choose a backend found on the local network or type its address, test the connection (latency or readable error), then finish (saves the slot) or skip. Can be reopened from the quick menu or search (Setup wizard). |
| Diagnostics | Info > Diagnostics (also in the **+** quick menu and search): launcher version, firmware version, SD card space used/free, IP address and Wi-Fi signal strength, SD cache size (app cache / maximum + key art), startup time to first frame and to usable UI, page open time last / max for every page, memory at rest (heap + key art), average frame time (last 120 rendered frames), last network error, and **Export log** which writes the report header and the launcher log to `sdmc:/switch/Alkuone/alkuone-export.txt`. |
| Backend setup (Local account only) | Page reachable from Backend > Setup guide, the **+** quick menu and search. Three steps: start the backend on the PC, connect the Switch to the same Wi-Fi (shows the exact address `PC-IP:port` to use and this Switch's local IP), then a live connection test and **Use this backend**, which fills and selects the backend slot in one press. A scan starts by itself when no address is known. |
| What's new | Page with the short release notes of the installed version, in clear text. Reachable from the **+** quick menu, Info and search; B returns to the previous page. |
| Local game servers | LAN port detection (7777/7778/7779/5595) merged with `GET /api/game-servers` from the backend API: name, host:port, version, players/max, online state. LAN-only servers take the Fortnite build of the backend on the same host; API entries accept `version`, `fortniteVersion`, `fortniteBuild`, `buildVersion` or `build`. Pick one as the local Play target (shown on the Play status strip). |
| Player profiles (Local account only) | Several local accounts saved on the SD card in `profiles.json` (name, account name, salted SHA-256 password fingerprint, avatar, basic stats: games launched, last played, created date). **No plain password is ever written to the SD card**: `profiles.json` (version 2) holds only `password_hash` and `password_salt`, and `config.ini` no longer writes `password=`. A profile with a custom password shows `password asked at launch`; the full password is requested only when the launch needs it, stays in RAM for the session and is never written to `alkuone.log`. A v1 `profiles.json` or a legacy `password=` line is migrated on first start (hashed, kept in RAM for the session, then removed from the file). The Home account chip opens a quick switcher; the Player profiles page (Profile > Player profiles, quick menu, search) lists every profile with avatar, password state and stats, creates a profile, edits its password, switches with Use and deletes with confirmation (at least one profile is kept). The active profile is rewritten into `UECommandLine.txt` at launch and is the account (`AUTH_LOGIN` / `AUTH_PASSWORD`) the backend uses; a launch increments its games launched and last played (shown on the quick-resume card). |
| Game server control (Local account only) | Servers > Game server (quick menu, search): shows the local game server state (`Stopped`, `Starting...`, `Online`, `Error`), connected players (with maximum when known), the chosen port (1024-65535, saved as `local_server_port`) and the last update time. Start, Stop and Restart buttons send the action in a worker thread; the page polls `GET /api/game-server/status` every 2 seconds while visible, so the UI stays fluid and the state updates by itself (optimistic `Starting...` / `Restarting...` / `Stopping...` while an action runs). Clear empty state when the backend has no game server routes (`Not provided`, with the expected contract). |
| Bot presets (Local account only) | Bot presets page (Game server > Bot presets, quick menu, search): lists the difficulty preset files exposed by the backend, each card showing name, description and its main values in readable key / value cells (camelCase and snake_case keys turned into words), an `Active` pill and an Apply button. Applying calls the backend so the preset is stored for the next match launch; the summary line shows the active preset. The list and active preset are cached on SD (`cache/bots.json`) with an `Offline, showing cached data` banner for offline reading; clean empty states when the route is missing or nothing is loaded. |
| MCP API layer | `source/mcp.cpp`: JSON-RPC 2.0 `POST /mcp` (`ping`, `tools/list`, `tools/call`) with API key headers (`X-API-Key`, `Authorization: Bearer`), route discovery on the Backend page, plus REST helpers used by Servers and Shop. Every call has a timeout and runs in a worker thread (never blocks the UI). All backend URLs live in this layer only. |
| Shop (Local account only) | Reads catalog and V-Bucks balance from the backend, shows items with rarity colour, price and owned state, buys with confirmation (success / refused / already owned), refreshes balance and locker after purchase. If the backend has no catalog endpoint yet, shows a clean empty state. Hidden in Epic Games account mode. |
| Connection test | HTTP backend, MCP API (`/fortnite/api`, lightswitch), TLS 443 proxy (`/__alkuone_health`), XMPP/WebSocket upgrade, game server port. |
| Fortnite NSO patches | Copies the official `.ips` files from the FortPatcher-NX release (`all_patches.zip`, tag `v20260515-2daa5a5`), for every version from 4.3.0 to 40.40. Enables NIFM and the PC save name. |
| SSL CA bypass | Installs the exefs patches of the `ssl` sysmodule (`disable_ca_verification`) that turn off certificate verification. |
| NIFM patch | Installs `nfim_ctest` (skips the network connection test). |
| Redirection | Adds a block to `/atmosphere/hosts/*.txt`: `*.epicgames.com`, `*.epicgames.dev`, `*.fortnite.com`, `*.unrealengine.com` -> server IP. |
| Command line | Writes `sdmc:/atmosphere/contents/010025400AECE000/romfs/UECommandLine.txt`: local mode uses the Reboot auth arguments (`AUTH_TYPE=epic`, `AUTH_LOGIN`, `AUTH_PASSWORD`), Epic mode uses the exchange code arguments (`AUTH_TYPE=exchangecode`, `AUTH_LOGIN=unused`, `AuthClient`, `AuthSecret`). Backs up the original. |
| Launch | `appletRequestLaunchApplication(010025400AECE000)`. |
| OTA | Once at startup (background), reads the latest GitHub release of `ota_repo`, compares it with the installed version and proposes **Update available** with the release notes in clear text. **Update** downloads `Alkuone.nro` next to the running NRO (`Alkuone.nro.part`), checks its exact size, the `NRO0` magic and its SHA-256, then swaps it in atomically (`Alkuone.nro.bak` backup) and offers to restart. On any mismatch nothing is replaced and the message says the update was not installed. The OTA page also has manual Check / Update / Restart buttons and shows the release notes. |
| Restore | Removes the patches, removes the hosts block and puts the original `UECommandLine.txt` back. |

## Files on the SD card

```
/switch/Alkuone/Alkuone.nro          the application (NRO)
/switch/Alkuone/config.ini           configuration (created on first launch)
/switch/Alkuone/epic_auth.txt        Epic Games device auth account (created by the Epic login)
/switch/Alkuone/data/images/         season key art cache (<season>.jpg, <season>.bg.jpg, .failed markers)
/switch/Alkuone/profiles.json        local player profiles (accounts, avatars, stats, salted password hashes, active profile; never a plain password)
/switch/Alkuone/screenshots/         screenshot gallery captures (alkuone-YYYYMMDD-HHMMSS.jpg)
/switch/Alkuone/backup/              backups: alkuone-backup-YYYYMMDD-HHMMSS.alb (config, profiles, caches)
/switch/Alkuone/cache/              offline cache: shop.json, servers.json, bots.json (version + date, auto-purged)
/switch/Alkuone/alkuone.log          startup, PERF (startup / frames / memory) and operation log, rotated at 256 KB
/switch/Alkuone/alkuone.log.old      previous log file (log rotation keeps at most 2 files)
/switch/Alkuone/UECommandLine.orig   backup of the original command line
/atmosphere/hosts/default.txt        "# >>> Alkuone" block added by the application
/atmosphere/exefs_patches/alkuone_fortnite/                    Fortnite NSO patches
/atmosphere/exefs_patches/alkuone_disable_ca_verification/     SSL bypass (ssl sysmodule)
/atmosphere/exefs_patches/alkuone_nfim_ctest/                  NIFM test bypass
/atmosphere/contents/010025400AECE000/romfs/UECommandLine.txt  game command line
```

Everything can be regenerated: the "Restore original state" menu removes the patches.

## Error codes in the log

Every failure written to `alkuone.log` carries a readable code: `[E-NET-03] Server not
responding (timeout)` in the log and `[E-NET-03]` with the time on Diagnostics
(last network error). Self check lines start with `[SELFCHECK] OK`,
`[SELFCHECK] FAIL [E-...]` or `[SELFCHECK] SKIP`.

| Code | Meaning |
|---|---|
| `E-NET-01` | No connection / offline |
| `E-NET-02` | Server not found (DNS) |
| `E-NET-03` | Server not responding (timeout) |
| `E-NET-04` | Connection refused (backend off or wrong port) |
| `E-NET-05` | Backend error (HTTP 5xx) |
| `E-NET-06` | API key refused (HTTP 401 / 403) |
| `E-NET-07` | TLS certificate refused |
| `E-NET-08` | Other network error |
| `E-NET-09` | Rate limit / server busy (HTTP 429) |
| `E-NET-10` | Route not found (HTTP 404) |
| `E-NET-11` | Other HTTP error |
| `E-CFG-01` | `config.ini` missing or unreadable |
| `E-CFG-02` | `config.ini` cannot be saved |
| `E-CFG-03` | Invalid value in `config.ini` (IP address, OTA repository) |
| `E-SD-01` | SD card write failed |
| `E-SD-02` | SD card free space low or unreadable |
| `E-ART-01` | Key art missing, broken or download interrupted |
| `E-CACHE-01` | Cache file write error (`sdmc:/switch/Alkuone/cache`) |
| `E-OTA-01` | Update source check failed (GitHub) |
| `E-OTA-02` | Update download or install failed |
| `E-TIME-01` | Console clock not set |
| `E-INT-01` | Self check stopped on an internal error |

The log is rotated: `alkuone.log` and `alkuone.log.old` at most (256 KB each).

## Configuration (`config.ini`)

```ini
play_mode=local            # account type: local (local Reboot account, private server) or epic (Epic Games account, official servers)
patch_version=all          # all (every FortPatcher-NX version) or one version, e.g. 40.40
server_ip=192.168.1.50     # IPv4 of the PC that hosts the Reboot server (or 127.0.0.1 later)
username=Player            # AUTH_LOGIN (if password is empty -> Player@projectreboot.dev)
# password= is never written by Alkuone: profiles.json stores a salted SHA-256 hash.
# A legacy plain password= line from an older version is read once, hashed and removed on next save.
ota_repo=paindepic/Alkuyone-Launcher  # GitHub repository of the Alkuone releases (default)
auto_update_check=true     # check the latest GitHub release at startup and propose the update
auto_select_fastest=true   # check every backend slot at startup and select the fastest online one
api_key=                   # API key of the active backend (copied from its slot)
default_slot=0             # default backend slot index
slot0_name=Local backend   # saved backend slot N: name, host, port, key, notes
slot0_host=192.168.1.50
slot0_port=3551
game_server_name=          # selected local game server target
game_server_host=
game_server_port=0
local_server_port=7777     # port used by Game server > Start / Restart (1024-65535)
auto_start_game_server=false  # Start with Play on the Game server page: start the local server before launching
sound_enabled=true         # discreet navigation sounds (Settings > Navigation sounds)
reduce_motion=false        # cut page, keyart, lift, pulse and spinner animations (Settings > Reduced motion)
local_api_enabled=false    # Local API on the LAN (Settings > Local API)
local_api_port=8765        # port of the console Local API (1024-65535)
local_api_enabled=false    # Local API on the LAN (Settings > Local API)
local_api_port=8765        # port of the console Local API (1024-65535)
theme=dark                 # dark (Graphite) or light (Daylight), Settings > Theme
text_size=normal           # normal, large or xlarge (Very large, for a TV), Settings > Text size
welcome_seen=true          # true once the first-run welcome page is passed (false on a fresh install)
lobby=alkuone.jpg          # lobby background
```

Can be edited on the console (Settings) or on a PC. English is the only interface language; an old `language=` line in existing files is ignored.

## Usage

1. Copy `Alkuone.nro` to `sdcard:/switch/Alkuone/Alkuone.nro`.
2. Atmosphère must have its `loader` (normal case with hekate/Atmosphère).
3. Launch Alkuone (preferably in full memory mode: hold `R` while starting hbmenu).
4. **Local account** (any version): select "Local account" on the first-run screen (or on
the Play page / in Settings). Open Servers or Backend and scan; the detected backend
   (for example on port 5595) is selected automatically, with its real HTTP port.
   Choose the Fortnite version in Play > Game options > Fortnite version / patches
   (or keep "All versions (auto)"), then press "Install patches & proxy" and restart the console.
   Press PLAY: the game connects to the Reboot server on the PC.
   Open **Backend** to save several backend slots (name, URL/IP, port, API key, notes),
   switch between them, set a default, test health and see MCP tools; **Setup guide**
   (or **+** > Backend setup) walks through the 3 steps and fills the slot for you.
   Open **Shop** to
   read the catalog and V-Bucks balance, buy an item and refresh the locker.
   **Servers** lists backends and local game servers (LAN ports + API); use a game
   server as Play target if needed, and open **Game server** to start, stop or
   restart the local server, pick its port and watch the connected players.
   Tap the account chip on **Play** to switch local profile in one press; **Player
   profiles** (Profile page, quick menu, search) creates and deletes profiles with
   confirmation and stores each password as a hash; **Bot presets** (Game server
   page, quick menu, search) browses the difficulty presets and applies one for the
   next match. Press **PLAY** once: the progress bar shows each step, **Cancel**
   stops the sequence, and the **LAST PROFILE** card below the hero replays directly
   with the last used profile. A custom profile password is asked at launch only,
   kept in RAM and never logged. Turn on **Start with Play** on the Game server page
   to start the local server as part of PLAY, and switch **Navigation sounds** on or
   off in Settings. Open **Players online** (quick menu or search) to list the players
   connected to the backend and refresh their state. Open **Screenshots** (quick menu
   or search) to capture the current screen, preview a capture and delete it with
   confirmation; files are saved in `sdmc:/switch/Alkuone/screenshots`. Turn on
   **Local API** in Settings to read the console state and launch a game from another
   device on the same Wi-Fi (address shown on the API address row). In Settings, **Theme**
   switches between Graphite (dark) and Daylight (light) and **Text size** between Normal,
   Large and Very large; both are saved and applied at startup without a flash. **Backup and
   restore** (Settings, quick menu, search) exports config, profiles and caches in one dated
   file in `sdmc:/switch/Alkuone/backup` and restores a chosen backup after confirmation.
   On a fresh install a short welcome page with a **Skip** button shows once before the
   account choice.
5. **Epic Games account** (current Fortnite): select "Epic Games account" on the first-run
   screen (or on the Play page / in Settings). Open Epic Games account and press
   "Sign in with Epic": scan the QR code or open the link on a phone or PC and validate
   the code shown on screen. Then "Prepare Epic mode", restart the console if the
   Fortnite patches were just installed, and press PLAY. Alkuone refreshes the exchange
   code and writes `UECommandLine.txt` at each launch. Servers, Backend and Shop are
   hidden in this mode.
6. **Without Internet** the launcher starts normally in offline mode: local account,
   patches and PLAY keep working; Play shows `Offline · ready to play` once the patches
   are installed. OTA, shop, network scan and Epic sign-in show a short offline message.
7. **Controller:** the sidebar footer always shows the active buttons. **A** selects,
   **B** goes back (never a dead end), **X** runs the page action, **Y** opens quick
   search, **L/R** change section and **+** opens the quick menu (account switch, network
   scan, updates, Settings, Reduced motion, restart, quit).

## PC side: local Reboot server

Epic domains are redirected to the PC IP, but Fortnite uses HTTPS (port 443) while
the backend listens on plain HTTP. `pc/reboot-lan-proxy.py` bridges the two
(TLS 443 -> backend HTTP port, WebSocket -> XMPP port). Use `--backend-port` if your
backend does not listen on 3551 (for example a backend on port 5595):

```
openssl req -x509 -newkey rsa:2048 -nodes -keyout key.pem -out cert.pem -days 3650 -subj "/CN=alkuone"
python pc/reboot-lan-proxy.py --cert cert.pem --key key.pem
python pc/reboot-lan-proxy.py --cert cert.pem --key key.pem --backend-port 5595
```

- Allow port 443 (and the backend HTTP port, 80, 7777 UDP) in the Windows firewall.
- Start the Reboot backend on the PC (default port 3551; Alkuone also detects 5595 and
  other common backend ports).
- Start the Reboot game server on the PC: port 7777 UDP (Reboot host).
- If the game version uses CloudStorage served by Lawin, replace `127.0.0.1` with the PC IP in `CloudStorage/DefaultEngine.ini` (XMPP address).
- On the console, `server_ip` = the LAN IP of the PC.

## Local backend API contract

All requests go through `source/mcp.cpp` (base `http://<host>:<port>`, timeout 4–6 s,
worker thread). If the slot has an API key, the launcher sends `X-API-Key: <key>` and
`Authorization: Bearer <key>` on every request.

| Route | Method | Response |
|---|---|---|
| `/api/health` | GET | `{"online":true,"version":"1.0.0"}` — optional Fortnite build keys `fortniteVersion`, `fortniteBuild`, `gameVersion`, `builds` (read by the network scan); fallback `POST /mcp` `ping` if missing |
| `/fortnite/api/version` | GET | `{"app":"fortnite","version":"18.30","branch":"Release-18.30","build":"444"}` — standard Lawin / Reboot route, read by the scan when the `/api/*` routes give no build |
| `/mcp` | POST | JSON-RPC 2.0: `initialize`, `ping`, `tools/list` → `{"tools":[{"name":"..."}]}`, `tools/call` → `{"content":[{"type":"text","text":"..."}]}` |
| `/api/game-servers` | GET | `{"servers":[{"name":"...","host":"192.168.1.50","port":7777,"version":"40.40","players":2,"maxPlayers":16,"online":true}]}` (`version` is normalized; `fortniteVersion`, `fortniteBuild`, `buildVersion`, `build` also accepted) |
| `/api/shop/catalog` | GET | `{"items":[{"id":"...","name":"...","price":1200,"rarity":"rare","image":"https://...","description":"...","owned":false}]}` (404 = not provided yet) |
| `/api/shop/balance` | GET | `{"vbucks":2800}` |
| `/api/shop/purchase` | POST | body `{"itemId":"..."}` → `{"status":"success\|refused\|already_owned","message":"...","balance":1600}` (409 = already owned, 402/403 = refused) |
| `/api/locker` | GET | `{"items":["id1","id2"]}` (strings or objects with `id`) |
| `/api/game-server/status` | GET | `{"state":"stopped\|starting\|online\|error","port":7777,"players":2,"maxPlayers":16,"message":"..."}` (404 = not provided yet) |
| `/api/game-server/start` | POST | body `{"port":7777}` → `{"status":"ok","state":"starting","message":"..."}` (404 = not provided yet) |
| `/api/game-server/stop` | POST | body `{"port":7777}` → `{"status":"ok","state":"stopped"}` |
| `/api/game-server/restart` | POST | body `{"port":7777}` → `{"status":"ok","state":"starting"}` |
| `/api/bots/presets` | GET | `{"active":"normal","presets":[{"id":"normal","name":"Normal","description":"...","values":{"aimSkill":0.5,"reactionMs":300}}]}` (flat preset objects also accepted; 404 = not provided yet) |
| `/api/bots/presets/apply` | POST | body `{"id":"normal"}` → `{"status":"ok","active":"normal"}`; the backend keeps this preset for the next match launch |
| `/api/players` | GET | `{"players":[{"name":"Player","state":"online\|in_lobby\|in_match\|away\|offline","level":12,"platform":"Switch"}]}` (a bare array is also accepted; 404 = not provided yet) |

## Local API exposed by the console (v1.1.0)

The console itself exposes a small HTTP API on the local network, so another
device on the same Wi-Fi can read its state and start a game. It listens on
TCP port 8765 by default (`local_api_port` in `config.ini`) and is switched on
or off in **Settings > Local API** (`local_api_enabled`). Settings shows the
address on the **API address** row: `http://<console-ip>:8765`.

| Route | Method | Response |
|---|---|---|
| `/` | GET | `{"ok":true,"name":"Alkuone","endpoints":["GET /api/status","POST /api/launch"]}` |
| `/api/status` | GET | `{"ok":true,"name":"Alkuone","version":"1.1.0","accountType":"local\|epic","profile":{"id":"p1","name":"Player","username":"Player@projectreboot.dev","passwordRequired":false},"gameServer":{"state":"online\|starting\|stopped\|error\|unknown","port":7777,"players":2,"maxPlayers":16,"startWithPlay":false},"backend":{"online":true,"host":"192.168.1.50","port":3551},"shop":{"balance":2800,"catalog":[{"id":"...","name":"...","price":1200,"rarity":"rare","owned":false}]},"launch":{"running":false,"step":""},"localApi":{"enabled":true,"port":8765,"address":"http://192.168.1.20:8765"}}` |
| `/api/launch` | POST | starts the one-button Play sequence on the console → `{"ok":true,"message":"Launch sequence started on the console."}`; refuses with `{"ok":false,"error":"..."}` when a launch is already running or when the active profile needs its password on the console |
| any route | any | when the Local API is off: HTTP 403 `{"ok":false,"disabled":true,"error":"Local API is disabled. Turn it on in Alkuone: Settings > Local API."}` |

Unknown routes answer HTTP 404 with a JSON error that lists the two valid
routes. Responses are JSON (`Content-Type: application/json; charset=utf-8`),
sent with `Connection: close` and CORS headers (`Access-Control-Allow-Origin: *`).
A wrong method on `/api/launch` answers HTTP 405. The server runs on its own
thread and never blocks the UI; the launch request is posted to the UI thread.
If the port is busy, the log says so and the rest of the launcher keeps working.

## OTA

The launcher reads the releases of `ota_repo` (GitHub API
`/repos/<ota_repo>/releases?per_page=20`), ignores drafts and keeps the highest
version (a prerelease newer than the installed build is offered too). The
release must contain the asset `Alkuone.nro` with its `size` and `digest`
(`sha256:...`); the release body is shown as the release notes.

The OTA repository defaults to `paindepic/Alkuyone-Launcher` (`ota_repo` in
`config.ini`). With `auto_update_check=true`, the launcher checks GitHub once at
startup, in the background. When a newer version exists, a dialog **Update
available** shows its version and release notes and offers **Update**. The
update downloads `Alkuone.nro` to `Alkuone.nro.part` next to the running NRO,
then checks, in this order:

1. exact file size against the release asset,
2. `NRO0` magic,
3. SHA-256 against the release asset digest.

If one check fails, the `.part` file is deleted, the running NRO is untouched
and the dialog states that the update was not installed (size or SHA-256
mismatch). When all checks pass, the old NRO is renamed to `Alkuone.nro.bak`, the
verified file is renamed in place (atomic swap, restored on error), a success
message appears and a restart is offered (`envSetNextLoad`). The OTA page also
has manual Check / Update / Restart buttons and shows the release notes.

The repository `version` file (version line + SHA-256 of the release NRO) is
kept up to date for older 0.5.0 launchers that still read it.

To publish a version: run `./build.sh`, create a release with tag `vX.Y.Z`
(not a prerelease, marked as latest) and attach `Alkuone.nro`, then update
`version` on `main` with the number and the hash (`sha256sum Alkuone.nro` in
Git Bash).

## Interface (Aurore / Cadran — Graphite)

Pro launcher look inspired by the Epic Games Launcher. Left rail with the
Alkuone emblem + wordmark, profile card, search and seven sections (Play,
Servers, Backend, Shop, Logs, Info, Settings). The interface is English-only.
Servers, Backend and Shop are hidden when the Epic Games account is selected. Right side:
page title in Burbank Big Condensed Bold (the Fortnite font) with a section
colour accent bar, hairline rule, then opaque graphite panels with real drop
shadows. Behind every screen, the blurred key art of the selected lobby
("Lobby background" in Profile) with directional scrims and the Alkuone emblem
as a watermark. Each section has its own accent colour on nav icons, the title
bar, status-strip kickers and search icon tiles: gold Play, teal Servers, blue
Backend, orange Shop, iris Logs, violet Info, amber Settings. The Shop uses a
rarity-coloured strip on each item (common grey, uncommon teal, rare blue, epic
violet, legendary amber, mythic gold). Fortnite gold is used for
primary actions (PLAY, Install, Sign in) and the active mode / tab / version;
blue marks selection and focus. No glassmorphism, no translucent panels, no
neon gradients, no emoji.

**Controller shortcuts:** **+** quick menu (switch account type, scan the
network, Backend setup, Player profiles, Game server, Bot presets, Players
online, Screenshots, check for updates, What's new, Diagnostics, Key art
manager, Settings, Reduced motion, restart, quit), A select,
B back (always returns; dialogs and the quick menu close with B), **L/R**
previous/next section (focus lands on the page's main control and hidden
sections are skipped), **X** context action (options, scan, filter, install,
check update, sign in...), **Y** quick search. Every page opens with a focusable
control (Info has an explicit Back to Play button, Settings/Profile/Game options
land on their first row). The quick search page lists every page and key action;
type a keyword ("backend", "patches", "ota", "shop", "epic", "account"...) and press
A on a result to jump there or run the action. A on the sidebar search card or X
on Settings opens the same search. In Epic Games account mode, local-only pages
and actions (Servers, Backend, Backend setup, Shop, Game server, Bot presets,
Scan the network, Test backend, Refresh shop) are filtered out. The v1.0.0
additions (one-button Play progress and failure cards, quick-resume card with an
amber strip, Navigation sounds row in Settings, Start with Play on Game server)
the v1.1.0 pages (Players online = teal cards with state pills, Screenshots =
blue accent cards with thumbnails and a gold-strip preview, Local API rows in
Settings) and the v1.2.0 additions (Theme, Text size and Backup and restore
rows in Settings, the Backup and restore page = amber accent with dated backup
cards and Restore buttons, the three-line welcome card with Skip and Continue)
follow the same Graphite cards, accent strips, status pills and empty states.
The **Daylight** light theme keeps the same layout, accents and gold primary
buttons on light surfaces (`kBase #F4F7FB`, panels `#FFFFFF`, ink `#0E1726`)
and uses the dark wordmark (`resources/img/alkuone_wordmark_dark.png`). The
three text sizes scale every label (1.0x / 1.25x / 1.5x) through Aurore's text
scale; single-line labels shrink back to their normal size when they no longer
fit and rows use minimum heights, so no text is cut even at Very large.
The sidebar footer shows the active buttons for the
current page (`A: select · B: back` and `L/R: sections · Y: search · +: menu`).

Navigation only refreshes the page being shown (logs, server cards, results,
avatars and recent activity are rebuilt only when their data changes), and the LAN
scan probes host ports in parallel batches, so the search completes in a few
seconds.

- Aurore is vendored in `third_party/aurore` (borealis fork + Cadran look).
- Visual system and tokens: `DESIGN.md`. Product context: `PRODUCT.md`.
- Home-made views: `source/views.cpp` (`paintBackdrop`, `paintPanel`, `Shell`,
  `Sidebar`, `Panel`, `RoundedImage`, `AuroraButton`, `NavItem`, `StatusPill`,
  `BusySpinner`, shared frame clock, key art textures). Season key art catalog and
  SD-card cache: `source/artwork.cpp`; the downloaded JPEG masters live outside the
  NRO in `assets/keyart/` (index in `assets/keyart/sources.json`).
  Epic sign-in QR code: Cadran `QrView` (`QrView(url, 150)` rebuilt when the URL changes).
  Screens: `source/screen.cpp`. Blurred lobby backdrops: `resources/img/backdrops/`.
- Text input: on-screen Aurore keyboard (no system keyboard).

## Performance and telemetry

The launcher writes `PERF` lines to `sdmc:/switch/Alkuone/alkuone.log` (file only,
they do not appear in the Logs page):

- `PERF startup first_frame_ms=<n>` — from `main()` to the first presented frame.
- `PERF startup ui_interactive_ms=<n>` — from `main()` to the first run-loop tick
  that can react to pad input (the interactive UI).
- `PERF frames n=300 avg_ms=<n> p95_ms=<n> max_ms=<n> avg_fps=<n>` — frame
  interval of 300 rendered frames (idle waits for input are not counted).
- `PERF memory <tag> heap_used=<n> heap_arena=<n> keyart_small=<n> small_bytes=<n> large_bytes=<n> total_used=<n>` —
  `newlib` heap (`mallinfo`), key art texture RAM and their sum. Tags: `startup`,
  `play_keyart_large` (crisp Play hero loaded), `play_large_released` (freed when
  leaving Play), `keyarts_small_cached` (each time the small cache grows while the
  version list is open).

Key art memory model: small 320×180 RGBA = 230,400 B per cached image (31 seasons
= 7,142,400 B ≈ 6.81 MiB); crisp 1600×900 RGBA = 5,760,000 B ≈ 5.49 MiB for the
single Play hero texture, held only while the Play page is open. `nvgDeleteImage` on
the Play hero is safe at runtime: the deko3d NanoVG backend defers the GPU texture
free to the next frame after its guard waits for the GPU.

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
- Official Epic login flow (device auth, exchange code, launch arguments): [YoshiCrystal9/FortniteSwitchLatestLauncher](https://github.com/YoshiCrystal9/FortniteSwitchLatestLauncher) (release 1.0.3).
- Version -> IPS mapping (`romfs/patches_versions.txt`): generated from the `@nsobid` build IDs of the FortPatcher-NX `Patches/*.pchtxt` files.

## Warnings

- The SSL CA bypass turns off certificate verification for the whole system
  (ssl sysmodule) while the patch is installed. OTA verifies a SHA-256, but
  downloading sensitive data is still risky. "Restore" removes the patch.
- Using a modded console with Atmosphère can lead to a Nintendo ban. Prefer an
  offline emuMMC.
- No anti-virus evasion.
