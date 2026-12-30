# Alkuone — "Graphite" design system

Interface built with **Aurore** (a borealis fork) and its **Cadran** widgets.
Version 0.2.3 replaced the old frosted-glass "Polar Night" look with **Graphite**.
Version 0.3.0 made the interface English-only, added the Epic Games account / local
account choice with QR sign-in and per-section accents. Version 0.4.0 adds the Shop
section (local account only), backend slots with health checks and MCP tool
discovery on the Backend page, local game servers with Play target selection on the
Servers page, and the unified MCP/API layer. Version 0.4.1 (v0.5.0 beta) dresses
every build with official Fortnite season key art (SD-card cache, no image in the
binary) and adds a shared-clock motion system with a Reduced motion setting.
Version 0.5.1 (v0.5.1 beta) adds the Backend setup page, the What's new page,
release notes in the update flow and installed / latest markers with the
approximate build size in the version list. Version 0.6.0 (v0.6.0 beta) adds
background slot health with latency and fastest-slot selection at startup, the
Key art manager page (progress, resume, cache size, clear), the Diagnostics
page (system, frame time, last network error, log export) and the Fastest
backend switch in Settings. Version 0.7.0 (v0.7.0 beta) adds measured speed on
Diagnostics (startup, page open time, memory at rest, SD cache size) and the
full offline mode with the amber **Offline, showing cached data** banner and
its update date on the Shop page. Version 0.8.0 (v0.8.0 beta) adds the Self
check page (teal accent rows with OK / FAIL pills and a gold `Do:` line on
FAIL), the Repair page (coral accent, every deletion confirmed) and the
3-step first-run backend wizard card. Version 0.9.0 (v0.9.0 beta) adds the
Player profiles page (amber accent, active profile header with avatar and
stats, profile cards with Use / Delete), the Game server page (teal accent,
state pill and message, live players, port picker, time of the last update,
Start / Restart / Stop footer) and the Bot presets page (iris accent, preset
cards with readable value cells, Active pill and Apply button, amber offline
cache banner). All three reuse the same panels, accent strips, pills and
empty-state cards. Version 1.0.0 adds the one-button Play progress card (gold
accent strip, current step label, Cancel button, 8 px progress bar) and
failure card (coral strip, alert icon, step and hint), the quick-resume LAST
PROFILE card on Play (amber strip, avatar, name, last played date and games
launched, Play again button), the password state line on the Profile page, the
Navigation sounds row in Settings, the Start with Play button on the Game
server page, and a lighter page transition (18 px slide, 8 px lift, fade in
0.18 s). Version 1.1.0 adds the Players online page (teal accent, player cards
with a coloured state pill and a Refresh players footer), the Screenshots page
(blue accent cards with 176x99 thumbnails, View / Delete buttons, a gold-strip
preview card with a 420x236 image and Close preview, Capture screenshot and
Refresh in the footer) and the Local API / API address rows in Settings
(teal accent, On/Off label). Version 1.2.0 adds the **Daylight** light theme
(same Graphite layout, light surfaces, dark ink, dark wordmark), three text
sizes (Normal, Large, Very large) for TV readability, the Backup and restore
page (amber accent, header card with Export backup / Refresh list, dated backup
cards with Restore buttons and a Newer pill for backups from a future version)
and the three-line first-run welcome card with Skip and Continue.
A solid, console-grade UI with the Fortnite identity (Burbank display face,
gold PLAY button, emblem), dark by default with a light variant.

## Themes and text sizes (v1.2.0)

Two complete palettes share the same tokens (globals in `vk`, switched by
`vk::setLightTheme()` before any view is built, plus `PaintColors` for the
custom painters). A change in Settings saves `config.ini`, switches the palette
and Aurore's theme variant (dialogs follow), then rebuilds the UI in place.

| Role | Dark (Graphite) | Light (Daylight) |
|---|---|---|
| Base ground `kBase` | `#0A0E14` | `#F4F7FB` |
| Rail `kRail` | `#0C1118` | `#EAF0F7` |
| Panel `kPanel` / `kPanelHi` | `#131B26` / `#1A2433` | `#FFFFFF` / `#F0F4FA` |
| Hairline `kLine` / `kLineSoft` | `#2A3A50` / `#1E2B3C` | `#C9D5E4` / `#DFE6F0` |
| Ink `kInk` / `kInkSoft` / `kInkMuted` | `#F2F6FB` / `#C3CDDB` / `#8E9DB2` | `#0E1726` / `#3A485C` / `#5F6E84` |
| Selection `kAccent` / `kIce` | `#3E8EFF` / `#4C9AFF` | `#2563EB` / `#1B6FD6` |
| State `kTeal` / `kAmber` / `kCoral` | `#3DD68C` / `#F0B03C` / `#F06A6A` | `#0B8A58` / `#A85E07` / `#C0363A` |
| Gold `kGold` / `kGoldHi` | `#FFD43B` / `#FFE27A` | `#A8670E` / `#C4831A` |
| Other `kIris` / `kViolet` / `kShop` | `#6E8BD6` / `#9B8CFF` / `#FF9A5C` | `#4058A6` / `#6846C8` / `#B8541E` |
| Wordmark | `alkuone_wordmark.png` (white) | `alkuone_wordmark_dark.png` (dark ink) |

Primary buttons keep the brand gold with dark ink in both themes; custom
painters (backdrop, panel, sidebar, focus ring, rounded images, aurora button,
pills, spinner) read their surfaces from `PaintColors` so both themes keep the
same depth and hierarchy.

Three text sizes (`text_size=normal|large|xlarge`, i.e. 1.0x / 1.25x / 1.5x)
use Aurore's text scale (`Application::setTextScale`). Single-line labels
(`makeLabel(..., true)`, `makeTitle`, `makeDisplay`) enable shrink-to-fit back
to their base size, so a long line shortens instead of being ellipsized; text
rows use minimum heights with vertical padding instead of fixed heights, and the
Settings page scrolls, so nothing is cut at Very large.

## Direction

**Thesis.** A professional game launcher: deep graphite chrome, opaque panels
that sit on real drop shadows, crisp 1 px hairlines, restrained blue selection,
a single gold call to action and a quiet accent colour per section. Behind
everything floats the blurred key art of the selected lobby, darkened by
directional scrims, with the Alkuone emblem as a low-opacity watermark.

**Keywords.** Pro, calm, solid, precise, Epic Games. No glassmorphism, no
translucent cards, no neon gradients, no gradient text, no emoji, no chaotic
colours: accents are disciplined, one per section.

## Palette

| Role | Key | Value |
|---|---|---|
| Base ground | `kBase` | `#0A0E14` |
| Navigation rail | `kRail` | `#0C1118` |
| Panel | `kPanel` | `#131B26` |
| Raised surface | `kPanelHi` | `#1A2433` |
| Hairline | `kLine` | `#2A3A50` |
| Soft hairline | `kLineSoft` | `#1E2B3C` |
| Ink | `kInk` | `#F2F6FB` |
| Secondary ink | `kInkSoft` | `#C3CDDB` |
| Muted ink | `kInkMuted` | `#8E9DB2` |
| Selection blue | `kAccent` / `kIce` | `#3E8EFF` / `#4C9AFF` |
| Success | `kTeal` | `#3DD68C` |
| Warning | `kAmber` | `#F0B03C` |
| Error | `kCoral` | `#F06A6A` |
| Fortnite gold | `kGold` / `kGoldHi` | `#FFD43B` / `#FFE27A` |
| Info violet | `kViolet` | `#9B8CFF` |
| Shop orange | `kShop` | `#FF9A5C` |
| Ink on gold | `kOnAccent` | `#0B0F14` |

Gold is reserved for primary actions (PLAY, Install, Sign in) and the active
mode / tab / version. Blue marks selection and focus. Green, amber and red only
carry state. Section accents: Play = gold, Servers and Game server = teal, Backend = blue
(`kAccent`), Shop = orange (`kShop`), Logs and Bot presets = iris, Info = violet,
Settings and Player profiles = amber;
used for the nav icon and selected state, the page-title accent bar, status-strip
kickers and quick-search icon tiles. Shop items use a rarity accent strip: common
grey, uncommon teal, rare blue, epic violet, legendary amber, mythic gold.

## Surfaces and background

- **Backdrop** (`paintBackdrop`, source/views.cpp): graphite vertical gradient,
  then the 1024×576 blurred key art of the selected lobby
  (`resources/img/backdrops/<id>.jpg`, pre-blurred JPEG) cover-fitted at 62 %
  opacity, a left-to-right scrim (`rgba(7,11,17,236)` → `132`), top and bottom
  vignettes, a soft blue rim light top-right and the Alkuone emblem watermark
  bottom-right at 5 % opacity. Fully static.
- **Season key art** (`source/artwork.cpp`, `data/images`): 31 official Fortnite
  season key arts (one per season of the 4.3.0–40.40 version list, 10.40 = Season X
  by default). The NRO carries none of them: at first launch the launcher downloads
  `<season>.jpg` (official 1600×900 key art) and `<season>.bg.jpg` (pre-blurred
  320×180) from the `assets/keyart` folder of the GitHub repository into
  `sdmc:/switch/Alkuone/data/images`. A season whose download fails gets a
  `.failed` marker (never retried in a loop), the pass stops after 3 failed seasons
  in a row, offline launches skip it, and a missing image falls back to a dark
  gradient tinted with the season colour. Both Play and the version list show the
  key art blurred, darkened and faded to black under the season title, cropped
  cover-fit (never stretched).
  **RAM policy (v0.5.0):** lists, backgrounds and version cards use the small
  320×180 `<season>.bg.jpg` (230,400 B each in RAM, decoded lazily on first draw,
  not at startup). The crisp 1600×900 `<season>.jpg` (5,760,000 B) is loaded by
  `keyartLargeTexture` only for the Play hero (`Panel::setKeyart(key, tint, true)`)
  and freed with `releaseKeyartLarge` when another page opens; deko3d defers the
  GPU texture free to the next frame, so runtime deletion is safe. The Versions
  page (31 cards, 123 chips) is built on first open.
- **Panel** (`Panel`, `paintPanel`): opaque `#151E2B → #111823` body, soft
  drop shadow drawn with `nvgBoxGradient` (blur 18, offset 6, growing on focus),
  1 px `#2B3B51` border blending to blue on focus, 1 px top highlight, optional
  3 px accent strip on server cards. `Panel::setKeyart` adds the key art
  background with a crossfade between the previous and current season, dark
  scrims (uniform dim, left text-column fade, bottom fade to black, light top
  shade) so text stays readable on every art. `crisp=true` uses the single large
  Play key art texture; otherwise the cached 320×180 background is used. Radii: 12 hero/onboarding and
  version cards, 10 sections and rows, 8 compact rows and controls.
- **Sidebar**: opaque rail `#0E141D → #090D14`, 1 px right hairline and a faint
  cast shadow on the content side.

## Focus and motion

- **One frame clock** (`vk::beginFrame`, fed once per Aurore run-loop iteration):
  a single clamped delta time drives every animation. No sleeps, no per-view
  timers; frames are requested only while something moves (`requestRedraw`).
- Focus ring: crisp 2.2 px white core (`#F5F8FF`) with a 5 px soft blue halo,
  eased in ~150 ms (`FocusTween`); the panel border shifts to blue at the same
  time.
- Nav item selected: translucent fill in the section accent (16 % alpha),
  matching 1 px border and 3 px left bar, white label, brightened accent icon.
  Focused nav item: stronger accent fill (20 %), bright accent border and bar,
  white label plus the focus ring, so the focused entry is always readable.
- Pages appear with a short slide (26 px, cubic-out) and fade (0.22 s).
- Cards lift 3 px with a soft shadow when focused or hovered; version cards
  also lift when one of their version chips holds the focus.
- Play status strip and the top-bar version pill pulse their border softly
  while a request is in flight; the top-bar `BusySpinner` turns during the same
  time without blocking anything. Toasts slide/fade in and out (Aurore
  NotificationManager).
- Key art crossfades (~0.33 s) between two seasons when moving the focus or
  hover on the version list, and on the Play hero when the active version
  changes.
- **Reduced motion** (Settings row, `reduce_motion=true`): the clock delta is 0,
  tweens snap, page transitions and key art crossfades are instant, the spinner
  and pulse stay static, and Aurore's own transitions are cut. No animation loop
  runs.

## Typography

- **Display (Burbank Big Condensed Bold, Fortnite face)**: `makeDisplay` for
  page titles (42 px), the home "FORTNITE" wordmark (54 px), primary button
  labels (21–32 px, gold buttons) and large empty-state titles. Loaded from
  `romfs:/font/BurbankBigCondensedBold.otf` with fallback to the system/Sora
  fonts for any missing glyph.
- **Sora Bold** (`makeTitle`, Cadran `display`): card titles, values, ghost
  button labels (15.5 px), pills (12.5 px).
- **System/Inter** (`makeLabel`): body 11.5–13 px, line height 1.35–1.4.
- **Kickers** (`makeKicker`): 11.5 px uppercase with 0.09 em tracking, muted ink
  (or gold/blue for context).

## Layout

- Window 1280×720 logical (Aurore scales to 1080p dock).
- Sidebar 272 px: emblem + ALKUONE wordmark + gold "SWITCH LAUNCHER" kicker,
  hairline, profile card, search field ("Find a setting"), "NAVIGATION" kicker,
  7 items (Play, Servers, Backend, Shop, Logs, Info, Settings; Servers, Backend
  and Shop are hidden in Epic Games account mode), spacer, network pill + version,
  controller hints.
- Content padding 20/36/18/36: page title in Burbank with a 6 px section accent
  bar + version pill, hairline rule, then the page stage.
- Home: hero panel over the active season key art (kicker, FORTNITE, subtitle,
  "ACCOUNT TYPE" switch with Epic Games account / Local account, "PRIVATE
  SERVER / EPIC ACCOUNT" selector + scan button; right column with the season
  kicker and display title over the art, status pill, status line, 66 px gold
  PLAY button and ghost prepare button; bottom account row with Options /
  Profile), 4-column status strip (pulses while a request runs), recent
  activity list. Epic mode shows the latest season; local mode follows the
  selected Fortnite version.
- Touch targets: every button and focusable row is at least 40–44 px high
  (primary CTAs 48–66 px).

## Pages

1. **Play** — described above. Status strip cells use their section accent on
   the kicker (Servers teal, Backend blue, Patches gold, XMPP/MCP iris).
2. **Servers** (local account only) — meta line + Scan in a scrolling column:
   server cards with accent strip, tags, status, Select / Use / Test XMPP/MCP, then
   **Local game servers** (LAN ports merged with the API): name, host:port, version,
   players, online pill, "Use for Play" target button and Fetch button. Backend
   cards show the detected Fortnite build as a gold `Fortnite 10.40` pill and the
   scan detail line ends with `· Fortnite 10.40`; LAN-only game servers take the
   build of their backend, and a scan that finds a backend fetches its game
   servers at once.
3. **Backend** (local account only) — scrolling column: active backend panel with
   HTTP / TLS 443 / MCP / XMPP pills, MCP status line (online, latency, version,
   tool count and names), Test MCP button, Setup guide + Scan network + Install patches & proxy,
   progress panel, **Backend slots** header with Add slot and slot cards (name,
   Default/Active/API key/notes pills, health pill, latency pill for every tested
   slot, version, Use / Set default / Test / Remove), then detected backends. At
   startup every saved slot is probed in parallel in the background (own thread,
   3 s timeout) without blocking the UI; when Fastest backend is on, the fastest
   online slot becomes the active slot.
3c. **Backend setup** (local account only, not in the rail; B returns to Backend)
   — three numbered step cards: 1 start the backend on the PC, 2 same Wi-Fi with
   the exact address to use on the Switch (`PC-IP:port` in gold, plus this
   Switch's local IP), 3 live connection test (status pill Online / Not reachable
   / Testing..., latency, short reason) with **Test connection** and **Use this
   backend** (fills and selects the backend slot in one press). Scans the network
   by itself when no address is known; the test runs again each time the page
   opens and whenever the address changes. Reachable from Backend > Setup guide,
   the + quick menu, search and X on the page (Test connection).
3b. **Shop** (local account only) — V-Bucks balance card with Refresh button and
   status line, locker count, scrolling item list: rarity tile, name, rarity kicker
   (OWNED marker), description, price, Owned/BUY button with confirmation dialog.
   Clean empty / unavailable states when the backend has no catalog.
4. **Logs** — All / Launcher / Backend / Patches tabs, filter field, console
   panel.
5. **Info** — emblem, wordmark, by static270, version, GPLv3 pill, short about
   panel (plain text, no marketing copy), bottom row with What's new, Diagnostics
   and Back to Play.
6. **Settings** — 17 rows in a scrolling column (46 px minimum, they grow
   with the text size): Account type, Epic Games account, Fortnite version,
   Internal files, Install folder (opens Patches & proxy), Server address, Local
   profile, Password, Reduced motion (On/Off), Navigation sounds (On/Off),
   Local API (On/Off), API address, Theme (Dark/Light), Text size (Normal/Large/
   Very large), Backup and restore (opens the backup page), Fastest backend
   (On/Off), OTA update.
6b. **Backup and restore** (not in the rail; B returns to Settings) — amber
   accent header panel (save icon, status line, **Export backup** and **Refresh
   list** buttons), **SAVED BACKUPS ON THE SD CARD** list with the count and
   total size, one card per backup (date, Alkuone version, profiles / cache / key
   art counts, size, **Restore** button; backups from a newer version show an
   amber strip, a **Newer** pill and a refusal message on Restore) and a Back
   button. Empty state card when no backup exists yet.
6c. **Welcome** (overlay card on a fresh install, shown once) — kicker WELCOME,
   title "Welcome to Alkuone", three icon lines (what the app does, account
   choices, files stay on the SD card), **Skip** and **Continue** buttons
   (Continue focused by default).
7. **Game options** — Fortnite version / patches, custom launch arguments, reset
   patches, back.
8. **Patches & proxy** — five status rows with pills, install button, note.
9. **OTA update** — version card, repository row, release notes panel (plain text
   of the latest GitHub release), progress, Update / Restart / Check buttons. At
   startup a background check proposes **Update available** with the notes;
   Update verifies size, `NRO0` magic and SHA-256 before the atomic swap, then
   offers a restart.
10. **Profile** — avatar header, 23-avatar grid, lobby background thumbnail
    picker (selecting a lobby also changes the blurred backdrop), Key art manager
    button.
11. **Epic Games account** — status, account, hint, sign-in well with link, code
    and 150 px QR code (`QrView`, visible while a sign-in is pending), sign
    in/out, how-it-works panel.
12. **Fortnite version** — scrolling season cards: "All versions (auto)" plus
    one card per season (31 cards, kicker + season title + version count over
    the season key art), with the 123 version buttons grouped in rows of 6
    (40 px, 136 px wide) inside their season card. Under each button a centred
    12 px detail line shows the approximate build size (`~1.2 MB`) and the
    `Installed` (teal) / `Latest` (gold) markers. The header line shows the
    selected, installed and latest versions. Selected version in gold; focus or
    hover lifts the card and crossfades the page key art to that season.
13. **Search** (Y) — search field + filterable list of every page and key
    action (Switch account type, Scan the network, Test backend, Check for
    updates). A opens the page or runs the action, X edits the search, B returns
    to the previous page. Local-only entries (including Backend setup) are
    hidden in Epic mode.
14. **What's new** (not in the rail; B and Back return to the previous page) —
    version header (icon tile, Alkuone version, "What changed in the installed
    version", Installed pill) and one short row per note with a teal check tile.
    Opened from the + quick menu, Info and search; notes live in
    `source/whatsnew.cpp`.
15. **Diagnostics** (not in the rail; B and Back return to Info) — two cards:
    SYSTEM (launcher version, firmware version with Atmosphere flag, SD card
    used/free, IP address and Wi-Fi signal strength) and PERFORMANCE AND ERRORS
    (average frame time of the last 120 rendered frames, last network error).
    Bottom: Export log button (writes the header plus `alkuone.log` to
    `sdmc:/switch/Alkuone/alkuone-export.txt`) and Back. Opened from Info, the +
    quick menu and search; X exports the log.
16. **Key art** (not in the rail; B and Back return to Profile) — header card
    (cache size in MB, cached/total seasons, missing and unavailable counts,
    state pill Downloading / Complete / Incomplete / Paused / Offline), a
    progress card (kicker DOWNLOAD, "Downloading key art · n/31 seasons · p%",
    8 px progress bar) visible while a pass runs, a HOW IT WORKS panel, and the
    Download missing / Clear cache / Back buttons. Opened from Profile, the +
    quick menu and search; X downloads missing key art.

## Controller shortcuts

- A: select. B: back (Search and What's new return to the page they were
  opened from; Backend setup returns to Backend).
- L / R: previous / next sidebar section; hidden sections are skipped in Epic
  mode; focus lands on the page's main control (PLAY on Play, Scan, tab,
  Install, Check update...).
- X: context action of the page (Game options, scan, log filter, search,
  version, install, check update, name, Epic sign-in, edit search, refresh shop).
- Y: quick search (Aurore keyboard, then results list).
- + (START): quick menu sheet on every screen (`cu::pick_actions`): switch
  account type, scan the network and Backend setup (local mode), check for
  updates, What's new, Diagnostics, Key art manager, Settings, Reduced motion
  (switch), Restart Alkuone, Quit Alkuone. B closes it. Aurore's global quit
  action is disabled so + never quits by itself.
- B always goes back (dialogs, quick menu and sheet close with B; Info has a
  focusable Back to Play button, and pages without an explicit landing target
  focus their first focusable row).
- Sidebar footer (12–12.5 px) shows the current page's X action and
  `L/R: sections · Y: search · +: menu`.
- Navigation refreshes only the visible page; unchanged lists (logs, servers,
  backend results, recent activity, avatars) are kept as-is.

## States and accessibility

- Buttons: idle, focus (ring + border), click (Aurore animation), busy text,
  hidden when not applicable.
- Pills: dot + text, never colour alone.
- Dialogs, toasts and errors: Cadran (`cu::notice`, `error`, `confirm_danger`,
  `notify`).
- Accessibility roles: CELL on focusable panels, BUTTON on buttons, rail focus
  defaults to the navigation group.

## Files

- `source/views.hpp` / `views.cpp`: palette, shared frame clock (`beginFrame`,
  `frameTime`, `frameDelta`, `motionEnabled`, `setBusy`, `busyPulse`), key art
  texture cache (`keyartTexture`, `clearMissingKeyart`, `keyartLargeTexture`,
  `releaseKeyartLarge`, `keyartCacheStats`), `initDisplayFont`,
  `paintBackdrop`, `paintPanel`, `paintFocusRing`, `Shell`, `Sidebar`, `Panel`,
  `RoundedImage`, `AuroraButton`, `NavItem`, `Dot`, `StatusPill`, `BusySpinner`.
- `source/artwork.hpp` / `artwork.cpp`: 31-season catalog, version→season map,
  SD-card cache paths, complete-JPEG validation (SOI + EOI), cache stats (MB),
  clear, and the resumable background download pass (no `.failed` marker on
  network errors; `.unavailable` only for HTTP 404).
- `assets/keyart/*.jpg`, `assets/keyart/bg/*.jpg`, `assets/keyart/sources.json`:
  official key art masters and their Fandom sources, served to the console over
  GitHub raw but never packed into the NRO.
- `source/screen.hpp` / `screen.cpp`: `AlkuoneActivity` and its 26 pages,
  quick menu, busy watchdog and network guards.
- `source/backup.hpp` / `backup.cpp`: dated single-file backup
  (`alkuone-backup-YYYYMMDD-HHMMSS.alb` in `sdmc:/switch/Alkuone/backup/`),
  header with app version and file list, list, restore with path whitelist and
  numeric version check (newer-version backups refused).
- `source/ota.hpp` / `ota.cpp`: GitHub release check and verified atomic NRO
  install. `source/whatsnew.hpp` / `whatsnew.cpp`: notes of the installed
  version shown on the What's new page.
- `source/perf.hpp` / `perf.cpp`: `PERF` telemetry lines (startup, frames,
  memory) written to `alkuone.log`.
- `resources/img/backdrops/*.jpg`: blurred lobby key art (7 selectable lobbies).
- `resources/font/BurbankBigCondensedBold.otf`: display face.
- `resources/img/alkuone_mark.png`, `alkuone_wordmark.png`,
  `alkuone_wordmark_dark.png`, `icon.jpg`: emblem, dark-theme wordmark,
  light-theme wordmark, NRO icon.
