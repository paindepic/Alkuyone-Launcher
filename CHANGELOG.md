# Changelog

All notable changes to Alkuone (Nintendo Switch launcher for Fortnite).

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
