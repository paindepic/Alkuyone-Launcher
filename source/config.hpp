#pragma once

#include <string>

namespace alkuone {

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
    std::string username = "Player";
    std::string password = "Rebooted";
    // GitHub repository "owner/repo" that hosts the OTA release.
    // Defaults to the Alkuone repository; an empty value in config.ini keeps this default.
    std::string otaRepo = "paindepic/Alkuyone-Launcher";
    // Check for an OTA update once at boot (when otaRepo is set).
    bool autoUpdateCheck = true;
    // UI language is English (the old "language" key in existing config.ini files is ignored).
    // First-run onboarding flag: false prompts the user to create a profile.
    bool profileCreated = false;
    // Extra launch arguments appended to UECommandLine.txt (Play > Options).
    std::string customArgs;
    // Last selected backend metadata (from the Backend LAN scanner).
    std::string backendName;
    int backendPort = 3551;
    int wsPort = 80;
    // Selected profile avatar filename in resources/img/avatars/ (e.g. og01.png).
    std::string avatar = "og01.png";
    // Selected lobby background filename in resources/img/lobby/ (e.g. alkuone.jpg).
    std::string lobby = "alkuone.jpg";

    // Load config.ini. Returns false if the file was missing or unreadable
    // (fields keep their defaults).
    bool load();
    bool save() const;
};

bool isValidIPv4(const std::string& text);
bool isValidOtaRepo(const std::string& text);

} // namespace alkuone
