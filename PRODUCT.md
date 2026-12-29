# Alkuone — product

**What.** Nintendo Switch homebrew (NRO) that prepares Fortnite Switch for
a local Reboot server: FortPatcher-NX NSO patches, SSL CA bypass, NIFM patch,
Atmosphère hosts redirection, UE command line and game launch.
OTA updates through GitHub.

**For whom.** Players with a Switch running Atmosphère (offline emuMMC
preferred) and a PC that hosts the Reboot server. The console is plugged into
the TV or held in the hands; the controller is the only input, and the console
is often used in the dark.

**Surface.** "Operate" application: a "Play" home page modelled on the Reboot
launcher (profile rail + search + sections on the left, cards and "Launch
Fortnite" button on the right), then Patches, Server, OTA update, Info.

**Product truth.** The only real actions: install/restore the patches, change
the configuration (`config.ini`), check/install an OTA update, launch Fortnite.
No game data is modified.

**Constraints.** 1280×720 logical (1080p dock scaled by Aurore), no mouse or
physical keyboard, input through an on-screen keyboard (Aurore IME), Aurore +
Cadran library (GPLv3) required for the UI.
