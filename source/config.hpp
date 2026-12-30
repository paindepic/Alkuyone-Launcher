#pragma once

#include <string>
#include <vector>

namespace alkuone {

// Saved local backend slot (name, address, port, API key, notes).
struct BackendSlot {
    std::string name;
    std::string host = "127.0.0.1";
    int port = 3551;
    std::string apiKey;
    std::string notes;
};

struct Config {
    // Account type / play mode: "local" (local Reboot account, private server,
    // any Fortnite version) or "epic" (Epic Games account, official servers).
    std::string playMode = "local";
    // FortPatcher-NX IPS set to install: "all" or a version from romfs/patches_versions.txt (e.g. "40.40").
    std::string patchVersion = "all";
    // IPv4 address of the machine that runs the local Reboot server.
    // 127.0.0.1 is kept for a future on-console backend.
    std::string serverIp = "127.0.0.1";
    // Reboot account used in the game command line (AUTH_LOGIN / AUTH_PASSWORD).
    // username is saved in config.ini. password is kept in RAM only (never
    // written to the SD card): profiles store a salted hash of it and ask for
    // the plain value at launch when a custom password is set.
    std::string username = "Player";
    std::string password = "";
    // GitHub repository "owner/repo" that hosts the OTA release.
    // Defaults to the Alkuone repository; an empty value in config.ini keeps this default.
    std::string otaRepo = "paindepic/Alkuyone-Launcher";
    // Check for an OTA update once at boot (when otaRepo is set).
    bool autoUpdateCheck = true;
    // At startup, check every saved backend slot and select the fastest online one.
    bool autoSelectFastest = true;
    // UI language is English (the old "language" key in existing config.ini files is ignored).
    // First-run onboarding flag: false prompts the user to create a profile.
    bool profileCreated = false;
    // Extra launch arguments appended to UECommandLine.txt (Play > Options).
    std::string customArgs;
    // Last selected backend metadata (from the Backend LAN scanner or a slot).
    std::string backendName;
    int backendPort = 3551;
    int wsPort = 80;
    // API key for the active backend (copied from the active slot).
    std::string apiKey;
    // Saved backend slots and the default slot index (-1 when none).
    std::vector<BackendSlot> backendSlots;
    int defaultSlot = -1;
    // Selected local game server target for local mode (empty port = none).
    std::string gameServerName;
    std::string gameServerHost;
    int gameServerPort = 0;
    // Port used by the Game server page to start / restart the local server.
    int localServerPort = 7777;
    // Start the local game server during the one-button Play sequence when set.
    bool autoStartGameServer = false;
    // Selected profile avatar filename in resources/img/avatars/ (e.g. og01.png).
    std::string avatar = "og01.png";
    // Selected lobby background filename in resources/img/lobby/ (e.g. alkuone.jpg).
    std::string lobby = "alkuone.jpg";
    // Reduced motion: cuts page, keyart, lift, pulse, spinner and toast animations.
    bool reduceMotion = false;
    // Discreet navigation sounds (UI tones), switchable in Settings.
    bool soundEnabled = true;
    // Local API exposed on the LAN by the console (Settings > Local API).
    bool localApiEnabled = false;
    int localApiPort = 8765;
    // Interface theme (Settings > Theme): "dark" (Graphite) or "light" (Daylight).
    std::string theme = "dark";
    // Text size (Settings > Text size): "normal", "large" or "xlarge".
    std::string textSize = "normal";
    // First-run welcome page passed. True by default so existing installs do not
    // see it; a fresh install sets it to false and saves it once the page is passed.
    bool welcomeSeen = true;

    // Slots found in config.ini by the last load() (before the default slot is
    // seeded). 0 on a fresh install: the first-run backend wizard is then shown.
    int loadedSlotCount = 0;

    // Load config.ini. Returns false if the file was missing or unreadable
    // (fields keep their defaults).
    bool load();
    bool save() const;
};

bool isValidIPv4(const std::string& text);
bool isValidOtaRepo(const std::string& text);

} // namespace alkuone
