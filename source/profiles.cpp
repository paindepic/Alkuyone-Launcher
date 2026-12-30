#include "profiles.hpp"

#include "fsutil.hpp"
#include "json.hpp"
#include "paths.hpp"
#include "sha256.hpp"

#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <map>

namespace alkuone {
namespace {

constexpr int kProfilesVersion = 2;
std::map<std::string, std::string> g_legacyPasswords;

bool isDefaultPassword(const std::string& password) {
    return password.empty() || password == "Rebooted";
}

} // namespace

const char* profilesPath() {
    static const std::string path = joinPath(kAppDir, "profiles.json");
    return path.c_str();
}

std::string profilePasswordHash(const std::string& password, const std::string& salt) {
    const std::string data = salt + ":" + password;
    return sha256Hex(data.data(), data.size());
}

std::string newPasswordSalt() {
    static unsigned counter = 0;
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%lld-%u-%p", static_cast<long long>(std::time(nullptr)), counter++,
                  static_cast<const void*>(&counter));
    return sha256Hex(buf, std::char_traits<char>::length(buf)).substr(0, 24);
}

void setProfilePassword(PlayerProfile& profile, const std::string& password) {
    if (isDefaultPassword(password)) {
        clearProfilePassword(profile);
        return;
    }
    profile.passwordSalt = newPasswordSalt();
    profile.passwordHash = profilePasswordHash(password, profile.passwordSalt);
}

void clearProfilePassword(PlayerProfile& profile) {
    profile.passwordHash.clear();
    profile.passwordSalt.clear();
}

bool takeLegacyProfilePassword(const std::string& id, std::string& out) {
    auto it = g_legacyPasswords.find(id);
    if (it == g_legacyPasswords.end()) {
        return false;
    }
    out = it->second;
    g_legacyPasswords.erase(it);
    return true;
}

ProfilesStore loadProfiles() {
    ProfilesStore store;
    std::string text;
    if (!readFile(profilesPath(), text)) {
        return store;
    }
    Json root;
    std::string err;
    if (!Json::parse(text, root, &err) || !root.isObject()) {
        return store;
    }
    const int version = root["version"].integer(0);
    if (version != 1 && version != kProfilesVersion) {
        return store;
    }
    store.activeId = root["active"].str();
    for (const auto& j : root["profiles"].items()) {
        if (!j.isObject()) {
            continue;
        }
        PlayerProfile p;
        p.id = j["id"].str();
        p.name = j["name"].str();
        p.username = j["username"].str();
        p.passwordHash = j["password_hash"].str();
        p.passwordSalt = j["password_salt"].str();
        // v1 files held the plain password: turn it into a fingerprint and keep
        // the plain value in RAM only, for this session.
        if (version == 1 && j.contains("password")) {
            const std::string legacy = j["password"].str();
            if (!isDefaultPassword(legacy)) {
                p.passwordSalt = newPasswordSalt();
                p.passwordHash = profilePasswordHash(legacy, p.passwordSalt);
                if (!p.id.empty()) {
                    g_legacyPasswords[p.id] = legacy;
                }
            }
        }
        if (!p.passwordHash.empty() && p.passwordSalt.empty()) {
            p.passwordSalt = newPasswordSalt();
        }
        p.avatar = j["avatar"].str("og01.png");
        p.created = static_cast<long long>(j["created"].number(0.0));
        p.lastPlayed = static_cast<long long>(j["last_played"].number(0.0));
        p.launches = j["launches"].integer(0);
        if (p.id.empty()) {
            p.id = "p" + std::to_string(store.profiles.size() + 1);
        }
        if (p.name.empty()) {
            p.name = p.username.empty() ? p.id : p.username;
        }
        if (p.username.empty()) {
            p.username = p.name;
        }
        if (p.avatar.empty()) {
            p.avatar = "og01.png";
        }
        store.profiles.push_back(std::move(p));
    }
    if (store.profiles.empty()) {
        store.activeId.clear();
    } else if (findProfile(store, store.activeId) == nullptr) {
        store.activeId = store.profiles.front().id;
    }
    return store;
}

bool saveProfiles(const ProfilesStore& store) {
    if (!ensureDir(kAppDir)) {
        return false;
    }
    Json root = Json::object();
    root["version"] = kProfilesVersion;
    root["active"] = store.activeId;
    Json list = Json::array();
    for (const auto& p : store.profiles) {
        Json j = Json::object();
        j["id"] = p.id;
        j["name"] = p.name;
        j["username"] = p.username;
        j["password_hash"] = p.passwordHash;
        j["password_salt"] = p.passwordSalt;
        j["avatar"] = p.avatar;
        j["created"] = static_cast<long>(p.created);
        j["last_played"] = static_cast<long>(p.lastPlayed);
        j["launches"] = p.launches;
        list.push(std::move(j));
    }
    root["profiles"] = std::move(list);
    const std::string path = profilesPath();
    const std::string part = path + ".part";
    if (!writeFile(part, root.dump())) {
        removeFile(part);
        return false;
    }
    removeFile(path);
    if (std::rename(part.c_str(), path.c_str()) != 0) {
        removeFile(part);
        return false;
    }
    return true;
}

PlayerProfile* activeProfile(ProfilesStore& store) {
    for (auto& p : store.profiles) {
        if (p.id == store.activeId) {
            return &p;
        }
    }
    return nullptr;
}

const PlayerProfile* findProfile(const ProfilesStore& store, const std::string& id) {
    for (const auto& p : store.profiles) {
        if (p.id == id) {
            return &p;
        }
    }
    return nullptr;
}

const PlayerProfile* findProfileByUsername(const ProfilesStore& store, const std::string& username) {
    const std::string want = toLower(trim(username));
    if (want.empty()) {
        return nullptr;
    }
    for (const auto& p : store.profiles) {
        if (toLower(trim(p.username)) == want) {
            return &p;
        }
    }
    return nullptr;
}

std::string newProfileId(const ProfilesStore& store) {
    int best = 0;
    for (const auto& p : store.profiles) {
        if (p.id.size() > 1 && p.id[0] == 'p') {
            const int n = std::atoi(p.id.c_str() + 1);
            if (n > best) {
                best = n;
            }
        }
    }
    return "p" + std::to_string(best + 1);
}

} // namespace alkuone
