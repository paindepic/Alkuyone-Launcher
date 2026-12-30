# Alkuone reference

Files on the SD card, log codes, `config.ini`, the PC-side Reboot server, the
backend and console API contracts, OTA updates and performance lines.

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
theme=dark                 # dark (Graphite) or light (Daylight), Settings > Theme
text_size=normal           # normal, large or xlarge (Very large, for a TV), Settings > Text size
welcome_seen=true          # true once the first-run welcome page is passed (false on a fresh install)
lobby=alkuone.jpg          # lobby background
```

Can be edited on the console (Settings) or on a PC. English is the only interface language; an old `language=` line in existing files is ignored.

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

## Local API exposed by the console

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

