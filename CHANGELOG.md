# Changelog

All notable changes to Alkuone (Nintendo Switch launcher for Fortnite).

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
