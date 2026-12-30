# Alkuone — product

**What.** Nintendo Switch homebrew (NRO) that launches Fortnite Switch with
one of two account types, chosen at first run and switchable on the Play page:
Epic Games account on the official servers (QR code or link sign-in, device
auth, exchange code command line; Servers and Backend hidden) or local account
on a private Reboot server (FortPatcher-NX NSO patches switchable per version,
SSL CA bypass, NIFM patch, Atmosphère hosts redirection, UE command line; LAN
detection of every local backend and game server). OTA updates through GitHub.
The interface is English-only.

**For whom.** Players with a Switch running Atmosphère (offline emuMMC
preferred) and a PC that hosts the Reboot server. The console is plugged into
the TV or held in the hands; the controller is the only input, and the console
is often used in the dark.

**Surface.** "Operate" application in the Graphite style (pro Epic Games
Launcher inspiration): rail with emblem + wordmark, profile, search and six
sections on the left; opaque panels with drop shadows over a blurred lobby
backdrop; Fortnite (Burbank) page titles, a section colour accent bar and a
gold PLAY button. Pages: Play (account type switch, backend / Epic account,
colour-coded status strip, recent activity), Servers and Backend (local account
only), Logs, Info, Settings, Game options, Patches & proxy, OTA update, Profile,
Epic Games account (sign-in link, code and QR code), Fortnite version, plus a
quick-search page (Y) listing every page and key action, filtered in Epic mode.
X runs the page's context action, L/R move between sections (skipping hidden
ones) and focus lands on the main control; B goes back.

**Product truth.** The only real actions: install/restore the patches, change
the configuration (`config.ini`), check/install an OTA update, launch Fortnite.
No game data is modified.

**Constraints.** 1280×720 logical (1080p dock scaled by Aurore), no mouse or
physical keyboard, input through an on-screen keyboard (Aurore IME), Aurore +
Cadran library (GPLv3) required for the UI.
