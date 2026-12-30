#include "config.hpp"

#include "fsutil.hpp"
#include "paths.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace alkuone {
namespace {

bool parseBool(const std::string& v) {
    std::string s = toLower(trim(v));
    return s == "1" || s == "true" || s == "yes" || s == "on";
}

} // namespace

bool isValidIPv4(const std::string& text) {
    std::string s = trim(text);
    int parts = 0;
    size_t pos = 0;
    while (pos <= s.size()) {
        size_t dot = s.find('.', pos);
        std::string part = s.substr(pos, dot == std::string::npos ? std::string::npos : dot - pos);
        if (part.empty() || part.size() > 3) {
            return false;
        }
        int value = 0;
        for (char ch : part) {
            if (ch < '0' || ch > '9') {
                return false;
            }
            value = value * 10 + (ch - '0');
        }
        if (value > 255) {
            return false;
        }
        ++parts;
        if (dot == std::string::npos) {
            break;
        }
        pos = dot + 1;
    }
    return parts == 4;
}

bool isValidOtaRepo(const std::string& text) {
    std::string s = trim(text);
    if (s.empty()) {
        return true; // empty disables OTA
    }
    size_t slash = s.find('/');
    if (slash == std::string::npos || slash == 0 || slash + 1 >= s.size()) {
        return false;
    }
    if (s.find('/', slash + 1) != std::string::npos) {
        return false;
    }
    std::string owner = s.substr(0, slash);
    std::string repo = s.substr(slash + 1);
    if (owner == "." || owner == ".." || repo == "." || repo == "..") {
        return false;
    }
    for (char ch : s) {
        bool ok = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') ||
                  ch == '-' || ch == '_' || ch == '.' || ch == '/';
        if (!ok) {
            return false;
        }
    }
    return true;
}

bool Config::load() {
    std::string text;
    if (!readFile(kConfigPath, text)) {
        return false;
    }
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#' || line[0] == ';' || line[0] == '[') {
            continue;
        }
        size_t eq = line.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        std::string key = toLower(trim(line.substr(0, eq)));
        std::string value = trim(line.substr(eq + 1));
        if (key == "play_mode") {
            std::string m = toLower(value);
            if (m == "epic" || m == "local") {
                playMode = m;
            }
        } else if (key == "patch_version") {
            if (!value.empty()) {
                patchVersion = value;
            }
        } else if (key == "server_ip") {
            if (isValidIPv4(value)) {
                serverIp = value;
            }
        } else if (key == "username") {
            username = value;
        } else if (key == "password") {
            // Legacy key: kept in RAM for migration, never written back.
            password = value;
        } else if (key == "ota_repo") {
            // An empty value keeps the default repository (paindepic/Alkuyone-Launcher).
            if (!value.empty() && isValidOtaRepo(value)) {
                otaRepo = value;
            }
        } else if (key == "auto_update_check") {
            autoUpdateCheck = parseBool(value);
        } else if (key == "auto_select_fastest") {
            autoSelectFastest = parseBool(value);
        } else if (key == "profile_created") {
            profileCreated = parseBool(value);
        } else if (key == "custom_args") {
            customArgs = value;
        } else if (key == "backend_name") {
            backendName = value;
        } else if (key == "backend_port") {
            int p = std::atoi(value.c_str());
            if (p > 0 && p <= 65535) {
                backendPort = p;
            }
        } else if (key == "ws_port") {
            int p = std::atoi(value.c_str());
            if (p > 0 && p <= 65535) {
                wsPort = p;
            }
        } else if (key == "api_key") {
            apiKey = value;
        } else if (key == "default_slot") {
            defaultSlot = std::atoi(value.c_str());
        } else if (key == "game_server_name") {
            gameServerName = value;
        } else if (key == "game_server_host") {
            gameServerHost = value;
        } else if (key == "game_server_port") {
            int p = std::atoi(value.c_str());
            if (p > 0 && p <= 65535) {
                gameServerPort = p;
            }
        } else if (key == "local_server_port") {
            int p = std::atoi(value.c_str());
            if (p >= 1024 && p <= 65535) {
                localServerPort = p;
            }
        } else if (key == "auto_start_game_server") {
            autoStartGameServer = parseBool(value);
        } else if (key == "sound_enabled") {
            soundEnabled = parseBool(value);
        } else if (key == "local_api_enabled") {
            localApiEnabled = parseBool(value);
        } else if (key == "local_api_port") {
            int p = std::atoi(value.c_str());
            if (p >= 1024 && p <= 65535) {
                localApiPort = p;
            }
        } else if (key.rfind("slot", 0) == 0) {
            // slot<N>_name, slot<N>_host, slot<N>_port, slot<N>_key, slot<N>_notes
            size_t us = key.find('_');
            if (us != std::string::npos) {
                int idx = std::atoi(key.substr(4, us - 4).c_str());
                std::string field = key.substr(us + 1);
                if (idx >= 0 && idx < 32) {
                    if (static_cast<size_t>(idx) >= backendSlots.size()) {
                        backendSlots.resize(static_cast<size_t>(idx) + 1);
                    }
                    BackendSlot& s = backendSlots[static_cast<size_t>(idx)];
                    if (field == "name") {
                        s.name = value;
                    } else if (field == "host") {
                        if (!value.empty()) {
                            s.host = value;
                        }
                    } else if (field == "port") {
                        int p = std::atoi(value.c_str());
                        if (p > 0 && p <= 65535) {
                            s.port = p;
                        }
                    } else if (field == "key") {
                        s.apiKey = value;
                    } else if (field == "notes") {
                        s.notes = value;
                    }
                }
            }
        } else if (key == "avatar") {
            if (!value.empty()) {
                avatar = value;
            }
        } else if (key == "reduce_motion") {
            reduceMotion = parseBool(value);
        } else if (key == "theme") {
            std::string t = toLower(value);
            if (t == "dark" || t == "light") {
                theme = t;
            }
        } else if (key == "text_size") {
            std::string t = toLower(value);
            if (t == "normal" || t == "large" || t == "xlarge") {
                textSize = t;
            }
        } else if (key == "welcome_seen") {
            welcomeSeen = parseBool(value);
        } else if (key == "lobby") {
            if (!value.empty()) {
                // Migrate the old Alcyone file name to Alkuone.
                lobby = (value == "alcyone.jpg") ? "alkuone.jpg" : value;
            }
        }
    }
    // Drop empty slot holes left by sparse keys.
    backendSlots.erase(std::remove_if(backendSlots.begin(), backendSlots.end(), [](const BackendSlot& s) {
                           return s.name.empty();
                       }),
                       backendSlots.end());
    loadedSlotCount = static_cast<int>(backendSlots.size());
    // First run after 0.3.0: seed one slot from the current active backend.
    if (backendSlots.empty()) {
        BackendSlot s;
        s.name = backendName.empty() ? "Local backend" : backendName;
        s.host = serverIp;
        s.port = backendPort > 0 ? backendPort : 3551;
        s.apiKey = apiKey;
        backendSlots.push_back(s);
        defaultSlot = 0;
    }
    if (defaultSlot < 0 || defaultSlot >= static_cast<int>(backendSlots.size())) {
        defaultSlot = 0;
    }
    return true;
}

bool Config::save() const {
    if (!ensureDir(kAppDir)) {
        return false;
    }
    std::string text;
    text += "# Alkuone configuration\n";
    text += "# Editable from the console (Settings) or on a PC.\n";
    text += "\n";
    text += "# Account type: local (local Reboot account, private server) or epic (Epic Games account, official servers).\n";
    text += "play_mode=" + playMode + "\n";
    text += "# FortPatcher-NX patches: all (every version) or one version (e.g. 40.40).\n";
    text += "patch_version=" + patchVersion + "\n";
    text += "\n";
    text += "# IPv4 address of the PC that hosts the local Reboot server.\n";
    text += "# 127.0.0.1 is kept for a future on-console backend.\n";
    text += "server_ip=" + serverIp + "\n";
    text += "\n";
    text += "# Local Reboot account sent to the game (AUTH_LOGIN).\n";
    text += "# The password is never saved here: profiles store a salted hash and\n";
    text += "# the plain password is asked at launch when one is set.\n";
    text += "username=" + username + "\n";
    text += "\n";
    text += "# GitHub repository for OTA updates, owner/repo format.\n";
    text += "# Default: paindepic/Alkuyone-Launcher.\n";
    text += "ota_repo=" + otaRepo + "\n";
    text += "auto_update_check=" + std::string(autoUpdateCheck ? "true" : "false") + "\n";
    text += "# At startup, check every saved backend slot and select the fastest online one.\n";
    text += "auto_select_fastest=" + std::string(autoSelectFastest ? "true" : "false") + "\n";
    text += "\n";
    text += "# First-run profile and launcher options.\n";
    text += "profile_created=" + std::string(profileCreated ? "true" : "false") + "\n";
    text += "custom_args=" + customArgs + "\n";
    text += "backend_name=" + backendName + "\n";
    text += "backend_port=" + std::to_string(backendPort) + "\n";
    text += "ws_port=" + std::to_string(wsPort) + "\n";
    text += "api_key=" + apiKey + "\n";
    text += "default_slot=" + std::to_string(defaultSlot) + "\n";
    text += "\n";
    text += "# Saved backend slots (slotN_name, slotN_host, slotN_port, slotN_key, slotN_notes).\n";
    for (size_t i = 0; i < backendSlots.size(); ++i) {
        const BackendSlot& s = backendSlots[i];
        text += "slot" + std::to_string(i) + "_name=" + s.name + "\n";
        text += "slot" + std::to_string(i) + "_host=" + s.host + "\n";
        text += "slot" + std::to_string(i) + "_port=" + std::to_string(s.port) + "\n";
        if (!s.apiKey.empty()) {
            text += "slot" + std::to_string(i) + "_key=" + s.apiKey + "\n";
        }
        if (!s.notes.empty()) {
            text += "slot" + std::to_string(i) + "_notes=" + s.notes + "\n";
        }
    }
    text += "\n";
    text += "# Local game server target picked on the Servers page.\n";
    text += "game_server_name=" + gameServerName + "\n";
    text += "game_server_host=" + gameServerHost + "\n";
    text += "game_server_port=" + std::to_string(gameServerPort) + "\n";
    text += "# Port used by the Game server page to start and restart the local game server.\n";
    text += "local_server_port=" + std::to_string(localServerPort) + "\n";
    text += "# Start the local game server during the one-button Play sequence.\n";
    text += "auto_start_game_server=" + std::string(autoStartGameServer ? "true" : "false") + "\n";
    text += "avatar=" + avatar + "\n";
    text += "lobby=" + lobby + "\n";
    text += "# Cut page, keyart, lift, pulse and spinner animations.\n";
    text += "reduce_motion=" + std::string(reduceMotion ? "true" : "false") + "\n";
    text += "# Discreet navigation sounds.\n";
    text += "sound_enabled=" + std::string(soundEnabled ? "true" : "false") + "\n";
    text += "# Local API exposed on the LAN by the console (Settings > Local API).\n";
    text += "local_api_enabled=" + std::string(localApiEnabled ? "true" : "false") + "\n";
    text += "local_api_port=" + std::to_string(localApiPort) + "\n";
    text += "# Theme: dark (Graphite) or light (Daylight).\n";
    text += "theme=" + theme + "\n";
    text += "# Text size for TV readability: normal, large or xlarge.\n";
    text += "text_size=" + textSize + "\n";
    text += "# First-run welcome page passed (shown once).\n";
    text += "welcome_seen=" + std::string(welcomeSeen ? "true" : "false") + "\n";
    return writeFile(kConfigPath, text);
}

} // namespace alkuone
