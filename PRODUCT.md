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

**Surface.** "Operate" application: a "Play" home page modelled on the Reboot
launcher (profile rail + search + sections on the left, play mode switch,
backend / Epic account card, cards and PLAY button on the right), then
Serveurs, Backend, Logs, Paramètres, Play > Options (version picker),
Fichiers internes, OTA, Profil and Compte Epic.

**Product truth.** The only real actions: install/restore the patches, change
the configuration (`config.ini`), check/install an OTA update, launch Fortnite.
No game data is modified.

**Constraints.** 1280×720 logical (1080p dock scaled by Aurore), no mouse or
physical keyboard, input through an on-screen keyboard (Aurore IME), Aurore +
Cadran library (GPLv3) required for the UI.
