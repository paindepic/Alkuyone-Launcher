# Alkuone — "Polar Night" design system

Interface built with **Aurore** (a borealis fork) and its **Cadran** look
(rail, cards, modals, vector icons, Sora). This file describes the visual
world specific to Alkuone, applied to every screen.

## Direction

**Thesis.** The Reboot launcher (rail on the left, cards on the right, action
bar at the bottom) set against a polar night: a deep midnight-blue background
crossed by blurred aurora veils (turquoise, glacier, iris) that drift slowly,
and translucent frosted-glass surfaces that let this light through. The
"blur" is global: every screen shares the same night, every card, button and
modal is glass.

**Keywords.** Calm, nocturnal, precise, high-end. No aggressive neon, no
gradient text, no coloured left border.

## Palette (polar night)

| Role | Key | Value |
|---|---|---|
| Top background | `night.top` | `#0A152A` |
| Bottom background | `night.bottom` | `#04070F` |
| Ink | `ink` | `#EEF4FF` |
| Secondary ink | `ink.soft` | `#BDCAE0` |
| Tertiary ink | `ink.muted` | `#8EA0BD` |
| Aurora turquoise | `aurora.teal` | `#2DE2C8` |
| Aurora glacier | `aurora.ice` | `#38BDF8` |
| Aurora iris | `aurora.iris` | `#7C5CFF` |
| Warning | `amber` | `#FFC257` |
| Error | `coral` | `#FF7A7A` |
| Ink on accent | `on.accent` | `#051320` |

All secondary inks are tinted with the blue of the night (never neutral
grey). Turquoise marks the active / ready state, amber the state to do,
iris an available update.

## Frosted glass (global effect)

`paintGlass` (source/views.cpp) draws each surface:

- two-layer soft drop shadow (black 24 + 20 out of 255, shifted down);
- translucent body: vertical gradient `rgba(36,54,92,168)` → `rgba(11,19,38,176)`;
- top highlight: white gradient 24 → 0 over 55% of the height;
- low inner shadow: black 34 over the bottom 28%;
- 1 px border in a gradient of white 52 (top left) → white 14 (bottom right).

The background is painted by `paintAurora`: night gradient, five aurora orbs
(3 nested radial gradients each for a Gaussian-like falloff), a dark veil on
the left half for rail readability, darkening at the top/bottom. With "reduce
motion" (or battery), the veils are frozen.

On OpenGL / GLES (desktop), `paintGlass` and `GlassSidebar` apply a real GPU
background blur through Aurore/NanoVG's `nvgBackdropBlur()` (sigma 18–22,
saturation 1.2–1.25, night tint). On Switch (`deko3d`), where `nvgBackdropBlur()`
returns `0`, rendering automatically falls back to the multi-layer translucent
frosted-glass body (soft shadows, top highlight, 1 px specular bevel and
diagonal border) over the already diffuse polar night.

The veil animation follows Aurore/Cadran's `effects::motion()` (dock mode,
handheld mode, reduce motion).

## Focus and motion

- Focus ring: turquoise → iris gradient, 2.2 px, soft 6 px halo; appears
  in ~150 ms (exponential smoothing `FocusTween`, frame-rate independent).
- Rail: the selected item has a turquoise → iris tinted glass pill and a
  3 px indicator bar with a turquoise → glacier gradient.
- Primary button: turquoise → glacier → iris gradient, top highlight, turquoise
  glow under the button that grows on focus; midnight ink text.
- The aurora veils drift on 60 to 100 s cycles (amplitude ~3%).
- Aurore animations are kept: click, modals, toasts, activity transitions.

## Typography

- **Titles, numbers, buttons, card titles**: Sora Bold (provided by
  Cadran, `font/sora_bold_latin.ttf`), 15 to 32 px.
- **Body text**: the console's system font (Inter on desktop), 11 to 14 px.
  Single weight (no fake bold).
- Scale: page title 32, primary button title 19, card title 15.5–17,
  body 13–14, metadata 11–12.5. Line height 1.35 for paragraphs.

## Geometry and rhythm

- Rail: 288 px, padding 26/20/16/20, `GlassSidebar` (background blur + 1 px right border).
- Content: padding 34/46/26/46; title + version pill at the top, stacked pages
  (`GONE` except the active page).
- Radii: cards 16, rows 14, buttons 14 (primary) / 12 (ghost), rail 12,
  pills and avatar fully rounded (pill / circle).
- Heights: home cards 84, Patches rows 64, Server rows ≥ 74,
  primary button 54–58, ghost 38–46, pill 28.
- Spacing: cards 10, rows 8, groups 18–24; more air above titles than below.

## Screen structure

1. **Play** (home, modelled on the Reboot capture): "Fortnite version" card
   (status pill Ready / To install), "Options" card (chevron to Server),
   "Reset" card (ghost button + confirmation), full-width "Launch Fortnite"
   bar at the bottom.
2. **Patches**: five status rows (NSO, SSL CA, NIFM, hosts, command line)
   + "Install / update patches" button.
3. **Server**: editable rows (IP, account, password, OTA repository,
   check at startup) with the value on the right and a chevron.
4. **OTA update**: current version, latest version, repository, progress bar,
   Check / Install / Restart buttons.
5. **Info**: brand, version, description, credits and licenses.

## States and accessibility

- Buttons: idle, focus (ring + glow), click (Aurore animation), busy
  ("Installing…", progress bar), disabled (button hidden when the action
  does not apply).
- Pills: coloured dot + text (never colour alone).
- Dialogs, toasts and errors: Cadran (`cadran::ui::notice`, `error`,
  `confirm_danger`, `notify`), which follow the theme and text size.
- Accessibility roles: CELL on focusable cards, BUTTON on buttons, the rail
  and search.

## Files

- `source/views.hpp` / `views.cpp`: palette, `paintAurora`, `paintGlass`,
  `paintFocusRing`, `Shell`, `GlassSidebar`, `GlassCard`, `RoundedImage`, `AuroraButton`, `NavItem`, `Dot`,
  `StatusPill`.
- `source/screen.hpp` / `screen.cpp`: `AlkuoneActivity` and its pages (Home with the
  Epic/local mode switch, Serveurs, Backend, Logs, Info, Paramètres, Play > Options,
  Version Fortnite, Fichiers internes, OTA, Profil, Compte Epic).
- `source/main.cpp`: Aurore startup.
- `resources/img/alkuone_mark.png`, `resources/img/alkuone_wordmark.png`, `icon.jpg`: rounded "A" mark from the provided blue-green logo, white "ALKUONE" wordmark, NRO icon.

## 0.2.2 UI refresh

- Images with rounded corners (avatars, thumbnails, lobby covers) use `RoundedImage`,
  which paints a clean rounded path with a thin inner edge / aurora ring. The old
  square gradient frames behind avatars are gone, so no square/white corners remain.
- All touchable controls are at least 44 px tall (Home mode switch, backend picker,
  scan button, version picker grid, Epic login/logout).
- Home shows the core play mode as a two-button segmented switch (primary = active
  mode), with a mode-specific kicker and subtitle, then backend/Epic account picker.
- Version picker: "Toutes versions (auto)" + grid of 123 versions, selected version
  highlighted with the primary gradient and a check icon.
- Reduced motion: aurora veils keep freezing through `effects::motion()`.
