# Alkuone — product

**What.** Nintendo Switch homebrew (NRO) that launches Fortnite Switch in two
modes: on the official Epic Games servers (Epic account device auth, exchange
code command line) or on a private local Reboot server (FortPatcher-NX NSO
patches switchable per version, SSL CA bypass, NIFM patch, Atmosphère hosts
redirection, UE command line), detects every local backend and game server,
and launches the game. OTA updates through GitHub.

**For whom.** Players with a Switch running Atmosphère (offline emuMMC
preferred) and a PC that hosts the Reboot server. The console is plugged into
the TV or held in the hands; the controller is the only input, and the console
is often used in the dark.

**Surface.** "Operate" application in the Graphite style (pro Epic Games
Launcher inspiration): rail with emblem + wordmark, profile, search and six
sections on the left; opaque panels with drop shadows over a blurred lobby
backdrop; Fortnite (Burbank) page titles and a gold JOUER button. Pages: Jouer
(mode switch, backend / Epic account, status strip, recent activity), Serveurs,
Backend, Logs, Info, Paramètres, Options de jeu, Patchs & proxy, OTA, Profil,
Compte Epic, Version Fortnite, plus a quick-search page (Y) listing every page
and key action. X runs the page's context action, L/R move between sections and
focus lands on the main control; B goes back.

**Product truth.** The only real actions: install/restore the patches, change
the configuration (`config.ini`), check/install an OTA update, launch Fortnite.
No game data is modified.

**Constraints.** 1280×720 logical (1080p dock scaled by Aurore), no mouse or
physical keyboard, input through an on-screen keyboard (Aurore IME), Aurore +
Cadran library (GPLv3) required for the UI.
