# Alkuone — "Graphite" design system

Interface built with **Aurore** (a borealis fork) and its **Cadran** widgets.
Version 0.2.3 replaced the old frosted-glass "Polar Night" look with **Graphite**
(0.2.4 adds controller shortcuts, the quick-search page and faster navigation/scan):
a solid, console-grade dark UI inspired by the Epic Games Launcher, with the
Fortnite identity (Burbank display face, gold PLAY button, emblem).

## Direction

**Thesis.** A professional game launcher: deep graphite chrome, opaque panels
that sit on real drop shadows, crisp 1 px hairlines, restrained blue selection
and a single gold call to action. Behind everything floats the blurred key art
of the selected lobby, darkened by directional scrims, with the Alkuone emblem
as a low-opacity watermark.

**Keywords.** Pro, calm, solid, precise, Epic Games. No glassmorphism, no
translucent cards, no neon gradients, no gradient text, no emoji, no rainbow
icon colours.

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
| Ink on gold | `kOnAccent` | `#0B0F14` |

Gold is reserved for primary actions (JOUER, installer, se connecter) and the
active mode / tab / version. Blue marks selection and focus. Green, amber and
red only carry state.

## Surfaces and background

- **Backdrop** (`paintBackdrop`, source/views.cpp): graphite vertical gradient,
  then the 1024×576 blurred key art of the selected lobby
  (`resources/img/backdrops/<id>.jpg`, pre-blurred JPEG) cover-fitted at 62 %
  opacity, a left-to-right scrim (`rgba(7,11,17,236)` → `132`), top and bottom
  vignettes, a soft blue rim light top-right and the Alkuone emblem watermark
  bottom-right at 5 % opacity. Fully static.
- **Panel** (`Panel`, `paintPanel`): opaque `#151E2B → #111823` body, soft
  drop shadow drawn with `nvgBoxGradient` (blur 18, offset 6, growing on focus),
  1 px `#2B3B51` border blending to blue on focus, 1 px top highlight, optional
  3 px accent strip on server cards. Radii: 12 hero/onboarding, 10 sections and
  rows, 8 compact rows and controls.
- **Sidebar**: opaque rail `#0E141D → #090D14`, 1 px right hairline and a faint
  cast shadow on the content side.

## Focus and motion

- Focus ring: crisp 2.2 px white core (`#F5F8FF`) with a 5 px soft blue halo,
  eased in ~150 ms (`FocusTween`); the panel border shifts to blue at the same
  time.
- Nav item selected: translucent blue fill (`rgba(62,142,255,34)`), blue 3 px
  left bar, white label, light-blue icon.
- No decorative animation on Switch: background and panels are static.
  Aurore's click, modal, toast and activity transitions stay as provided.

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
- Sidebar 272 px: emblem + ALKUONE wordmark + "SWITCH LAUNCHER" kicker,
  hairline, profile card, search field, "NAVIGATION" kicker, 6 items (Jouer,
  Serveurs, Backend, Logs, Info, Paramètres), spacer, network pill + version,
  controller hints.
- Content padding 20/36/18/36: page title in Burbank + version pill, hairline
  rule, then the page stage.
- Home: hero panel (kicker, FORTNITE, subtitle, "MODE DE JEU" segmented switch,
  "BACKEND LOCAL / COMPTE EPIC" selector + scan button, right column with status
  pill, status line, 66 px gold JOUER button and ghost prepare button, bottom
  account row with Options / Profil), 4-column status strip, recent activity
  list.
- Touch targets: every button and focusable row is at least 40–44 px high
  (primary CTAs 48–66 px).

## Pages

1. **Jouer** — described above.
2. **Serveurs** — meta line + Rechercher, empty panel with emblem, server cards
   with accent strip, tags, status, Sélectionner / Tester XMPP/MCP.
3. **Backend** — current backend panel with HTTP / TLS 443 / MCP / XMPP pills,
   Scanner le réseau (primary) + Installer patchs & proxy, progress panel,
   detected backends list.
4. **Logs** — Tout / Lanceur / Backend / Patchs tabs, filter field, console
   panel.
5. **Info** — emblem, wordmark, by static270, version, GPLv3 pill, about panel.
6. **Paramètres** — 11 rows (mode de jeu, compte Epic, version Fortnite, langue,
   thème Graphite, fichiers internes, dossier, IP, profil, mot de passe, OTA).
7. **Options de jeu** — version Fortnite / patchs, arguments personnalisés,
   réinitialiser, retour.
8. **Patchs & proxy** — five status rows with pills, install button, note.
9. **Mise à jour OTA** — version card, repository row, progress, update/restart.
10. **Profil** — avatar header, 23-avatar grid, lobby thumbnail picker
    (selecting a lobby also changes the blurred backdrop).
11. **Compte Epic** — status, account, hint, login link well, login/logout,
    how-it-works panel.
12. **Version Fortnite** — "Toutes versions (auto)" + 123-version grid (44 px
    buttons), selected state in gold.
13. **Recherche** (Y) — search field + filterable list of every page and key
    action (Basculer le mode de jeu, Scanner le réseau, Tester le backend,
    Vérifier les mises à jour); A opens the page or runs the action, X edits the
    search, B returns to the previous page.

## Controller shortcuts

- A: select. B: back (Recherche returns to the page it was opened from).
- L / R: previous / next sidebar section; focus lands on the page's main
  control (JOUER on Jouer, Rechercher, Scanner, tab, Installer, Vérifier…).
- X: context action of the page (Options de jeu, scanner, filtre des logs,
  rechercher, version, installer, vérifier MAJ, nom, connexion Epic, modifier
  la recherche).
- Y: quick search (Aurore keyboard, then results list).
- Sidebar footer shows the current page's X action, plus "L/R : sections",
  "Y : recherche" and "+ : quitter".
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

- `source/views.hpp` / `views.cpp`: palette, `initDisplayFont`, `paintBackdrop`,
  `paintPanel`, `paintFocusRing`, `Shell`, `Sidebar`, `Panel`, `RoundedImage`,
  `AuroraButton`, `NavItem`, `Dot`, `StatusPill`.
- `source/screen.hpp` / `screen.cpp`: `AlkuoneActivity` and its 13 pages.
- `resources/img/backdrops/*.jpg`: blurred lobby key art (7 selectable lobbies).
- `resources/font/BurbankBigCondensedBold.otf`: display face.
- `resources/img/alkuone_mark.png`, `alkuone_wordmark.png`, `icon.jpg`: emblem,
  wordmark, NRO icon.
