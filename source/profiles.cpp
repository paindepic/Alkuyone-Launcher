#include "profiles.hpp"

#include "fsutil.hpp"
#include "json.hpp"
#include "paths.hpp"

#include <cstdio>
#include <cstdlib>

namespace alkuone {
namespace {

constexpr int kProfilesVersion = 1;

} // namespace

const char* profilesPath() {
    static const std::string path = joinPath(kAppDir, "profiles.json");
    return path.c_str();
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
    if (root["version"].integer(0) != kProfilesVersion) {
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
        p.password = j["password"].str();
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
        j["password"] = p.password;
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
