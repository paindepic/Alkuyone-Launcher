# Changelog

All notable changes to Alkuone (Nintendo Switch launcher for Fortnite).

## 1.3.9

- **Backend page redesigned**: the Backend page no longer lists backend slots
  and a separate "detected on LAN" list. It has one button, **Detect backend**,
  that scans the network, verifies MCP and XMPP on every candidate and selects
  one working backend (MCP and XMPP both confirmed, lowest latency first). A
  single card shows the detected backend with its MCP and XMPP status. If no
  backend has both MCP and XMPP, the best partial backend is selected and the
  missing check is named.
- **Reliable backend detection**: detection only keeps HTTP backends (a game
  server without an HTTP backend is never listed as a backend). MCP is
  confirmed with a real API probe when the route check is not enough, and the
  XMPP check only accepts a real WebSocket upgrade answer (101 / XMPP), not a
  plain HTTP reply on the same port. Branding: Retilted and CoreV2 are told
  apart by their answers; a plain HTTP 200 on GET / on port 5595 is CoreV2;
  every other backend that answers is a Reboot backend (LawinServer / Reboot).
- **Game servers kept separate**: the Servers page now shows only the game
  server sessions returned by the backend API (no LAN backend cards, no LAN
  scan results merged into the list). `verifyBackendConnection` no longer
  probes game server ports; its report covers HTTP, TLS 443, MCP and XMPP.
- **Play and search texts**: the Play strip says "Detect in Backend" and the
  quick search / quick menu entry is "Detect backend".

## 1.3.8

- **Startup fix**: the 1.3.7 trace went past sound, Epic account, profiles
  and stopped right after `Local API: listening on port 8765`, on the
  `std::thread(...).detach()` of the local API server. libnx implements
  `pthread_create`, `pthread_join` and thread exit, but not
  `__syscall_thread_detach`: `pthread_detach()` returns `ENOSYS` (88), so
  `std::thread::detach()` throws `std::system_error`, and the temporary
  `std::thread` object's destructor then calls `std::terminate()` because the
  thread is still joinable. That is the stop, with no further log line. Every
  `std::thread(...).detach()` in the launcher (local API, key art download,
  LAN scan, slot checks, Epic sign-in, OTA install, game server, self check,
  backup and others) now goes through `runDetached()` in `source/threads.hpp`:
  the thread object is kept in a list and a reaper thread joins finished
  threads, so their stack and handle are released through the normal
  `pthread_join` path.

## 1.3.7

- **Background tasks no longer block each other**: Epic sign-in (device-code
  polling, up to 5 minutes), OTA installation (download, up to 5 minutes) and
  the LAN scan (up to a minute) ran in `a::async`, which has a single worker
  thread. While one of them was running, every other async task (page
  refreshes, backend probes, OTA check, self check) waited behind it. They now
  run on their own thread, like the key art download.
- **JSON parser depth limit**: `Json::parse` is a recursive descent parser
  with no nesting limit, so a very deeply nested document (a hostile or
  corrupted response from a LAN backend, or a damaged cache file) could
  overflow the stack. Documents nested more than 64 levels deep are now
  rejected with an error.

## 1.3.6

- **Startup fix (root cause)**: `sound::init` called `audoutOpenAudioOut` with
  a 128-byte (`char outName[0x80]`) stack buffer, but libnx declares the
  device name output as 0x100 bytes and the Switch audio service zero-fills
  all 256 bytes. The write went past the end of the frame and zeroed the
  calling `AlkuoneActivity` constructor's saved registers and locals: in
  1.3.5 the stack slot that kept the address of `epicAuth_.displayName` was
  zeroed, so the move-assignment after `loadEpicAuth()` wrote through a null
  pointer. The launcher now uses the default audio output that
  `audoutInitialize()` already opens (sample rate read with
  `audoutGetSampleRate()`), like libnx's own audio example; the redundant
  reopen with the too-small buffer is gone. The previous 1.3.1-1.3.5 startup
  stops were the same overflow at different stack layouts.

## 1.3.5

- **Startup fix (sound)**: the 1.3.4 trace ended at `>sound.logged`, i.e. the
  launcher stopped inside the `free()` of the hand-rolled buffer built for the
  `"Sound: output ready/off"` log line (a sized delete on a buffer the
  compiler had assembled by hand). That log line now uses a plain string
  literal, and `addLog` gained a `const char*` overload so no temporary
  `std::string` is created at the call site. The allocator's own
  constructor/destructor pair now manages the buffer.

## 1.3.4

- **Startup trace committed on every step**: the 1.3.3 trace showed
  `>sound.logged` as its last line, but its markers were written on a file
  left open, so the last markers could be lost before reaching the SD card.
  Each marker now opens, writes and closes `startup_trace.txt`, so its size
  is committed at once and the last line is the real last step reached.

## 1.3.3

- **Startup trace for the 1.3.x opening problem**: from the first line of
  `main()` to the first frame, the launcher writes
  `sdmc:/switch/Alkuone/startup_trace.txt`. Each line goes straight to the
  file (`open`/`write`), with no memory allocation and no stdio, so the last
  line shows the exact step reached when the launcher stops. Every
  `alkuone.log` call is marked at each stage (`enter`, `ts`, `line`, `flock`,
  `fpath`, `frotate`, `fopen`, `fwrite`, `fflush`, `fclose`, `file`, `lock`,
  `push`, `done`) and the theme, sound and main-loop steps have their own
  markers.

## 1.3.2

- **Fix: the launcher not opening on 1.3.x**: the 1.3.1 startup log
  (`Startup: sound` was the last line) placed the crash in `sound::init`. The
  navigation sounds no longer use a worker thread: each tone is rendered into
  the next free buffer of a 4-buffer ring and appended to the Switch audio
  output (`audout`) from the calling thread, which plays them in order in the
  background. When the ring is busy the tone is dropped, so the interface
  never waits on sound. `Sound: output ready` or `Sound: output off` is logged
  at startup.

## 1.3.1

- **Startup diagnosis**: the launcher logs each startup step (`Startup: display
  prefs`, `Display prefs: palette`, `theme variant`, `text scale`, `done`,
  `Startup: reduce motion`, `Startup: sound`, `Startup: config summary`) so a
  launcher that stops before the first frame can be located from `alkuone.log`.
- **Theme changes reuse the static command memory**: a Switch theme change
  (`setThemeVariant`) recorded the static deko3d command list again at the end
  of its fixed 4 KB chunk; the list (and the two framebuffer bind lists kept in
  the same chunk) is now recorded again from the start of the chunk, so the
  command memory is reused instead of running out.

## 1.3.0

- **Fortnite build detection**: a network scan now reads the Fortnite version
  served by each detected backend and shows it on the server card (`Fortnite
  10.40` pill), in the scan log and detail line (`· Fortnite 10.40`) and in the
  connection test (`Fortnite build: 10.40`). Sources, in order: `GET /api/health`
  (`fortniteVersion`, `fortniteBuild`, `gameVersion`, `builds`...), `GET
  /api/game-servers`, `GET /api/game-server/status`, then the Lawin / Reboot
  route `GET /fortnite/api/version` (`version`, `branch`). Build strings are
  normalized (`Release-10.40-CL-9380822` → `10.40`), build numbers alone
  (`444`) are ignored, and a backend that does not say shows no pill.
- **Local game servers**: LAN-only game servers take the version of the backend
  on the same host, `GET /api/game-servers` entries accept `fortniteVersion`,
  `fortniteBuild`, `buildVersion` and `build` as well as `version`, and a scan
  that finds a backend immediately fetches its game servers.
- **Scan verification**: the backend and game server scan (HTTP backends,
  versioncheck-only backends, marker backends, TCP game servers, MCP tools,
  game server status, full /24 scan) was checked against local mock servers;
  all checks pass.

## 1.2.0

- **Themes** (Settings > Theme, `theme=dark|light`): **Graphite** dark and
  **Daylight** light. The light theme keeps the same layout, the same section
  accents and the same gold primary buttons on light surfaces, with a dark
  wordmark; Aurore dialogs follow the theme too (`setThemeVariant`). The choice
  is saved in `config.ini`, applied at startup before the first view exists
  (no flash of another theme) and a change in Settings rebuilds the current
  page in place.
- **Text sizes** (Settings > Text size, `text_size=normal|large|xlarge`):
  **Normal**, **Large** (1.25x) and **Very large** (1.5x) for reading on a TV.
  Single-line labels shrink back to their normal size instead of being cut or
  ellipsized, rows use minimum heights and grow with the text, and the Settings
  page and sidebar hints adapt so nothing is clipped.
- **Backup and restore** (Settings > Backup and restore, quick menu, search):
  **Export backup** writes the configuration, the profiles and the caches in
  one dated file `sdmc:/switch/Alkuone/backup/alkuone-backup-YYYYMMDD-HHMMSS.alb`
  (config.ini, profiles.json, `cache/*.json`, `data/images/*.jpg`). The file
  notes the Alkuone version, profiles, cache and key art counts and the size of
  every entry; the page lists every backup on the SD card (newest first).
  **Restore** asks for confirmation with the exact list of what will be
  replaced, then restores config, profiles and caches and reloads the launcher
  (theme, text size, profiles and caches) without a restart. A backup made by a
  newer Alkuone version is refused with a clear message. Export and restore run
  on a worker thread.
- **Safer first start**: on a fresh install a short welcome page shows in three
  lines what Alkuone does, with **Continue** and **Skip**, before the account
  choice. Passing it stores `welcome_seen=true` and the page never comes back;
  existing installs skip it.
- **Quality**: Self check works without a backend: network checks that cannot
  run (backend unreachable, Epic mode, offline, no OTA repository) are marked
  **SKIPPED** instead of FAIL, the summary reads `N OK · M FAIL · K SKIPPED`
  and only a real FAIL opens Repair. The Key art page reads its cache on a
  worker thread, the Diagnostics export writes on a worker thread and the
  Diagnostics page counts key art without re-reading every JPEG, so no screen
  blocks for more than 200 ms. No TODO, no dead code, docs updated.

## 1.1.0

- **Local API on the LAN** (Settings > Local API, `local_api_enabled`,
  `local_api_port`): the console exposes a small HTTP API on port 8765. Settings
  shows the address (`http://<console-ip>:8765`) and switches the API on or off.
  `GET /api/status` returns version, active profile, game server state, V-Bucks
  balance, shop catalog and launch state; `POST /api/launch` starts the Play
  sequence on the console (refused with a clear message while a launch runs or
  when the profile password must be typed on the console). When the API is off,
  every request answers HTTP 403 with a JSON message that says how to turn it
  on. The server runs on its own thread and never blocks the UI.
- **Players & friends** (Local account only): Players online page (quick menu,
  search, Game server footer) lists the players online on the backend with name,
  state (online, in lobby, in match, away, offline), level and platform, with a
  Refresh players button and clean empty states (nobody online, route missing
  HTTP 404/501, offline). Backend contract: `GET /api/players`.
- **Screenshot gallery** (quick menu, search): Capture screenshot takes a
  picture of the current screen (caps:sc JPEG capture) and saves it in
  `sdmc:/switch/Alkuone/screenshots/alkuone-YYYYMMDD-HHMMSS.jpg`. Thumbnails with
  date and size, View opens a large preview, Delete asks for confirmation and
  removes the file from the SD card. Clear message if the console refuses the
  capture.
- **Finishing**: same Graphite style, English text checked, no TODO, README with
  the full API contract (backend routes and the console Local API), CHANGELOG
  and docs updated.

## 1.0.0

- **One-button Play** (Home): a single press runs the whole sequence with a
  progress bar and the name of the current step: **Checking profile** (local
  profile and password, server address), **Patches** (installed only when one is
  missing), **Game server** (only when Start with Play is on, 2 s timeout) and
  **Launching Fortnite**. Epic mode runs Checking profile, Epic sign-in,
  Launching Fortnite. A **Cancel** button stops the sequence cleanly at the next
  checkpoint. If a step fails, the card names the step with the hint to fix it
  and a dialog repeats the detail; the button goes back to PLAY. The launch
  request is sent in under 2 seconds once patches are ready and no game server
  start is requested.
- **Quick resume**: the last used profile stays on the Play page in a **LAST
  PROFILE** card with its avatar, name, last played date and time, games
  launched and a **Play again as <name>** button that switches to it and starts
  the sequence.
- **Account security**: `profiles.json` (version 2) stores a salted SHA-256
  fingerprint (`password_hash`, `password_salt`) instead of the plain password,
  and `config.ini` no longer writes `password=`. A profile with a custom
  password shows `password asked at launch`; the full password is requested
  only when the launch needs it, stays in RAM for the session and is never
  written to the log. A v1 `profiles.json` or a legacy `password=` line is
  migrated on first start (hashed, kept in RAM for the session, then removed
  from the file). The profile page shows the password state.
- **Finishing**: lighter page transition (18 px slide, 8 px lift and fade in
  0.18 s), discreet navigation tones generated on the console (focus, select,
  back, error; no audio files, silent fallback) with a **Navigation sounds**
  switch in Settings (`sound_enabled` in `config.ini`), and **Start with Play**
  on the Game server page (`auto_start_game_server` in `config.ini`).
- **Docs**: README, CHANGELOG, DESIGN, PLAN and PRODUCT updated for 1.0.0.

## 0.9.0 (beta)

- **Player profiles** (Play account chip, Profile > Player profiles, quick menu):
  several local accounts saved on the SD card in `profiles.json` (name, avatar,
  account name, password (plain in 0.9.0, replaced by a salted hash in 1.0.0), basic stats: games launched, last played, created
  date). Quick switch from the Home account chip without opening Settings;
  create a profile, delete one with confirmation (at least one profile is
  kept). The active profile is copied into `config.ini`, rewritten into
  `UECommandLine.txt` when patches are installed, and is the account
  (`AUTH_LOGIN` / `AUTH_PASSWORD`) the backend uses at launch.
- **Game server control** (Servers > Game server, quick menu, search): shows the
  local game server state (`Stopped`, `Starting...`, `Online`, `Error`), the
  connected players, the chosen port (1024-65535) and the last update time.
  Start, Stop and Restart in one button each; network calls run in worker
  threads and the state is polled every 2 seconds on the page, so the UI stays
  fluid and updates by itself. Backend contract: `GET /api/game-server/status`,
  `POST /api/game-server/start`, `/stop`, `/restart` (body `{"port": N}`).
- **Bot presets** (Bot presets page from the Game server page, quick menu,
  search): lists the difficulty preset files exposed by the backend with their
  main values in a readable layout, an `Active` marker, and an Apply button;
  the applied preset is stored by the backend for the next match launch. The
  list and active preset are cached on the SD card for offline reading. Backend
  contract: `GET /api/bots/presets`, `POST /api/bots/presets/apply`.
- **Finishing**: same Graphite style on the new pages (accent strips, pills,
  status colours), no empty page (clear empty states when a backend route is
  missing or offline), English text checked, dead code and TODO removed.

## 0.8.0 (beta)

- **Self check page** (Diagnostics > Self check, quick menu, search): one
  button runs 11 checks and shows **OK** or **FAIL** for each, with a line that
  says what to do on a FAIL: SD card write, key art presence and integrity,
  backend health (`/api/health`), shop catalog, shop balance, locker, game
  servers, console clock, config file read, GitHub update source access and
  minimum free space (100 MB). Results are logged with error codes.
- **First-run wizard** in 3 steps (choose a detected backend or type its
  address, test the connection, finish or skip). It shows only when no backend
  slot is saved in `config.ini` and is skipped when a slot is already in place.
  It can be reopened from the quick menu, search or Info.
- **Repair page** (Self check > Repair): **Repair everything** in one button
  (reset the configuration, clear the caches, download the missing key art
  again) plus the three actions separately. Every deletion shows a
  confirmation; patches, the Epic sign-in and Fortnite files are kept.
- **Cleanliness**: log rotation capped at 2 files of 256 KB (`alkuone.log`,
  `alkuone.log.old`), readable error codes in the log and on Diagnostics
  (`E-NET-xx`, `E-CFG-xx`, `E-SD-xx`, `E-ART-xx`, `E-CACHE-xx`, `E-OTA-xx`,
  `E-TIME-xx`, table in README), no TODO left in the source.

## 0.7.0 (beta)

- **Measured speed**: the Diagnostics page shows the startup time to the first
  frame and to the usable UI, the open time of every page (last / max, with
  `PERF page` and `PERF stage` lines in the log) and the memory at rest
  (heap + key art textures).
- **Full offline mode**: without Wi-Fi the launcher opens normally, shows the
  downloaded key art, the last known shop and locker and the cached game
  servers with their update date, and shows an **Offline, showing cached data**
  banner on the Shop page. No empty page, no endless spinner; cached data is
  refreshed in the background once the network is back.
- **Network robustness**: every request has a maximum delay (connect and total
  timeout, 300 s cap and 30 s stall abort for downloads), GET requests retry
  once on a transient failure (curl error, HTTP 5xx) with a 250 ms pause, and
  the main loop and worker threads catch errors so a network failure never
  closes the launcher.
- **Clean SD cache**: `sdmc:/switch/Alkuone/cache` (`shop.json`, `servers.json`)
  stores the cache format version, the app version and the update date on every
  file. Entries from another version, older than 7 days or above the 512 KB
  total are purged automatically (oldest first). The total cache size is shown
  on Diagnostics.

## 0.6.0 (beta)

- **Backend slot health**: every saved slot is probed in the background at
  startup (parallel, 3 s timeout, UI never blocked). The latency is shown next
  to each slot. With **Fastest backend** on (Settings, `auto_select_fastest=true`),
  the fastest online slot is selected automatically at startup.
- **Key art manager** (Profile, + quick menu, search): background download of
  all missing key art with visible progress, resume after a Wi-Fi drop, valid
  files skipped (no duplicates), cache size in MB and **Clear cache**.
- **Diagnostics page** (Info, + quick menu, search): launcher version, firmware
  version, SD card space, IP address and Wi-Fi signal strength, average frame
  time of the last 120 rendered frames, last network error, and **Export log**
  to `sdmc:/switch/Alkuone/alkuone-export.txt`.
- Cleanup: dead code and stale fields removed, all interface text in English.

## 0.5.1 (beta)

- **Launcher update from GitHub releases**: once at startup in the background,
  reads the latest release, compares it with the installed version and offers
  **Update available** with the release notes. Update checks the size, `NRO0`
  magic and SHA-256, swaps the NRO atomically and offers a restart; a mismatch
  replaces nothing and says so.
- **Backend setup page**: 3 steps, exact address for the Switch (PC IP + port
  and Switch IP), live connection test, **Use this backend**.
- **What's new page** with the short notes of the installed version.
- **Version list**: Installed / Latest markers and approximate build size.
- README, DESIGN, PLAN and PRODUCT updated.

## 0.5.0 (beta)

- Short English network errors with a next step, clean offline mode, 30 s busy
  watchdog, on-device `PERF` telemetry (startup, frame time, memory).
- Season key art cache on the SD card (crisp hero only on Play, lazy lists).
- Versions page built on first open.

## 0.4.1

- Official Fortnite season key art per build, shared-clock motion system and
  Reduced motion setting.

## 0.4.0

- Shop section (local account), backend slots with health checks and MCP tool
  discovery, local game servers, unified MCP/API layer.
