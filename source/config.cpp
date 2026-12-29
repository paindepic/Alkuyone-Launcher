#include "config.hpp"

#include "fsutil.hpp"
#include "paths.hpp"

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
            password = value;
        } else if (key == "ota_repo") {
            // An empty value keeps the default repository (paindepic/Alkuyone-Launcher).
            if (!value.empty() && isValidOtaRepo(value)) {
                otaRepo = value;
            }
        } else if (key == "auto_update_check") {
            autoUpdateCheck = parseBool(value);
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
        } else if (key == "language") {
            if (!value.empty()) {
                language = value;
            }
        } else if (key == "avatar") {
            if (!value.empty()) {
                avatar = value;
            }
        } else if (key == "lobby") {
            if (!value.empty()) {
                // Migrate the old Alcyone file name to Alkuone.
                lobby = (value == "alcyone.jpg") ? "alkuone.jpg" : value;
            }
        }
    }
    return true;
}

bool Config::save() const {
    if (!ensureDir(kAppDir)) {
        return false;
    }
    std::string text;
    text += "# Alkuone - configuration\n";
    text += "# Fichier modifiable depuis la console (page Serveur) ou sur PC.\n";
    text += "\n";
    text += "# Mode de jeu : local (serveur prive Reboot) ou epic (serveurs officiels Epic Games).\n";
    text += "play_mode=" + playMode + "\n";
    text += "# Patchs FortPatcher-NX : all (toutes versions) ou une version precise (ex: 40.40).\n";
    text += "patch_version=" + patchVersion + "\n";
    text += "\n";
    text += "# Adresse IPv4 de la machine qui heberge le serveur Reboot local\n";
    text += "# (PC du serveur, ou 127.0.0.1 quand le backend tournera sur la console).\n";
    text += "server_ip=" + serverIp + "\n";
    text += "\n";
    text += "# Compte Reboot envoye au jeu (AUTH_LOGIN / AUTH_PASSWORD).\n";
    text += "username=" + username + "\n";
    text += "password=" + password + "\n";
    text += "\n";
    text += "# Depot GitHub des mises a jour OTA, au format owner/repo.\n";
    text += "# Defaut : paindepic/Alkuyone-Launcher.\n";
    text += "ota_repo=" + otaRepo + "\n";
    text += "auto_update_check=" + std::string(autoUpdateCheck ? "true" : "false") + "\n";
    text += "\n";
    text += "# Profil cree au premier lancement + options lanceur.\n";
    text += "profile_created=" + std::string(profileCreated ? "true" : "false") + "\n";
    text += "custom_args=" + customArgs + "\n";
    text += "backend_name=" + backendName + "\n";
    text += "backend_port=" + std::to_string(backendPort) + "\n";
    text += "ws_port=" + std::to_string(wsPort) + "\n";
    text += "language=" + language + "\n";
    text += "avatar=" + avatar + "\n";
    text += "lobby=" + lobby + "\n";
    return writeFile(kConfigPath, text);
}

} // namespace alkuone
