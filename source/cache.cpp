#include "cache.hpp"

#include "fsutil.hpp"
#include "json.hpp"
#include "paths.hpp"
#include "version.hpp"

#include <algorithm>
#include <ctime>
#include <utility>

namespace alkuone::cache {
namespace {

std::string shopPath() {
    return joinPath(dirPath(), "shop.json");
}

std::string serversPath() {
    return joinPath(dirPath(), "servers.json");
}

std::string botsPath() {
    return joinPath(dirPath(), "bots.json");
}

long long nowSeconds() {
    return static_cast<long long>(std::time(nullptr));
}

std::string dateText(long long epoch) {
    std::time_t tt = static_cast<std::time_t>(epoch);
    std::tm tmBuf{};
    localtime_r(&tt, &tmBuf);
    char buf[24];
    std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d %02d:%02d", tmBuf.tm_year + 1900, tmBuf.tm_mon + 1,
                  tmBuf.tm_mday, tmBuf.tm_hour, tmBuf.tm_min);
    return buf;
}

// Reads the common header; false when the file is from another format/app
// version or older than the allowed age.
bool readHeader(const std::string& path, Json& root, long long& updated, std::string& updatedText) {
    std::string text;
    if (!readFile(path, text)) {
        return false;
    }
    std::string err;
    if (!Json::parse(text, root, &err) || !root.isObject()) {
        return false;
    }
    if (root["cache_version"].integer(0) != kFormatVersion) {
        return false;
    }
    if (root["app_version"].str() != kAppVersion) {
        return false;
    }
    updated = static_cast<long long>(root["updated"].number(0.0));
    const long long age = nowSeconds() - updated;
    if (updated <= 0 || age > kMaxAgeSeconds || age < -86400) {
        return false;
    }
    updatedText = root["updated_text"].str();
    if (updatedText.empty()) {
        updatedText = dateText(updated);
    }
    return true;
}

Json baseObject(long long updated) {
    Json root = Json::object();
    root["cache_version"] = kFormatVersion;
    root["app_version"] = std::string(kAppVersion);
    root["updated"] = static_cast<long>(updated);
    root["updated_text"] = dateText(updated);
    return root;
}

bool writeJson(const std::string& path, const Json& root) {
    if (!ensureDir(dirPath())) {
        return false;
    }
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
    purge();
    return true;
}

} // namespace

const char* dirPath() {
    static const std::string dir = joinPath(kAppDir, "cache");
    return dir.c_str();
}

long long totalBytes() {
    long long total = 0;
    for (const auto& name : listDir(dirPath())) {
        const long long sz = fileSize(joinPath(dirPath(), name));
        if (sz > 0) {
            total += sz;
        }
    }
    return total;
}

void purge() {
    struct Entry {
        std::string path;
        long long updated;
        long long bytes;
    };
    std::vector<Entry> keep;
    for (const auto& name : listDir(dirPath())) {
        const std::string path = joinPath(dirPath(), name);
        if (endsWith(toLower(name), ".part")) {
            removeFile(path);
            continue;
        }
        Json root;
        long long updated = 0;
        std::string updatedText;
        if (!endsWith(toLower(name), ".json") || !readHeader(path, root, updated, updatedText)) {
            removeFile(path);
            continue;
        }
        keep.push_back(Entry{path, updated, fileSize(path)});
    }
    long long total = 0;
    for (const auto& e : keep) {
        total += e.bytes > 0 ? e.bytes : 0;
    }
    if (total <= kMaxBytes) {
        return;
    }
    // Oldest first until the folder fits the limit again.
    std::sort(keep.begin(), keep.end(), [](const Entry& a, const Entry& b) { return a.updated < b.updated; });
    for (const auto& e : keep) {
        if (total <= kMaxBytes) {
            break;
        }
        removeFile(e.path);
        total -= e.bytes > 0 ? e.bytes : 0;
    }
}

void clear() {
    for (const auto& name : listDir(dirPath())) {
        removeFile(joinPath(dirPath(), name));
    }
}

ShopSnapshot loadShop() {
    ShopSnapshot snap;
    Json root;
    if (!readHeader(shopPath(), root, snap.updated, snap.updatedText)) {
        return snap;
    }
    snap.balance = root["balance"].integer(-1);
    snap.lockerKnown = root["locker_known"].boolean(false);
    for (const auto& j : root["items"].items()) {
        ShopItem item;
        item.id = j["id"].str();
        item.name = j["name"].str();
        item.rarity = j["rarity"].str();
        item.description = j["description"].str();
        item.price = j["price"].integer(0);
        item.owned = j["owned"].boolean(false);
        if (!item.id.empty() || !item.name.empty()) {
            snap.items.push_back(std::move(item));
        }
    }
    for (const auto& j : root["locker"].items()) {
        if (!j.str().empty()) {
            snap.locker.push_back(j.str());
        }
    }
    snap.valid = true;
    return snap;
}

bool saveShop(const ShopSnapshot& snap) {
    const long long updated = snap.updated > 0 ? snap.updated : nowSeconds();
    Json root = baseObject(updated);
    root["balance"] = snap.balance;
    root["locker_known"] = snap.lockerKnown;
    Json items = Json::array();
    for (const auto& item : snap.items) {
        Json j = Json::object();
        j["id"] = item.id;
        j["name"] = item.name;
        j["rarity"] = item.rarity;
        j["description"] = item.description;
        j["price"] = item.price;
        j["owned"] = item.owned;
        items.push(std::move(j));
    }
    root["items"] = std::move(items);
    Json locker = Json::array();
    for (const auto& id : snap.locker) {
        locker.push(Json(id));
    }
    root["locker"] = std::move(locker);
    return writeJson(shopPath(), root);
}

ServersSnapshot loadServers() {
    ServersSnapshot snap;
    Json root;
    if (!readHeader(serversPath(), root, snap.updated, snap.updatedText)) {
        return snap;
    }
    for (const auto& j : root["servers"].items()) {
        GameServerInfo gs;
        gs.name = j["name"].str();
        gs.host = j["host"].str();
        gs.port = j["port"].integer(0);
        gs.version = j["version"].str();
        gs.players = j["players"].integer(-1);
        gs.maxPlayers = j["max_players"].integer(-1);
        gs.online = j["online"].boolean(false);
        if (!gs.host.empty()) {
            snap.servers.push_back(std::move(gs));
        }
    }
    snap.valid = true;
    return snap;
}

bool saveServers(const ServersSnapshot& snap) {
    const long long updated = snap.updated > 0 ? snap.updated : nowSeconds();
    Json root = baseObject(updated);
    Json servers = Json::array();
    for (const auto& gs : snap.servers) {
        Json j = Json::object();
        j["name"] = gs.name;
        j["host"] = gs.host;
        j["port"] = gs.port;
        j["version"] = gs.version;
        j["players"] = gs.players;
        j["max_players"] = gs.maxPlayers;
        j["online"] = gs.online;
        servers.push(std::move(j));
    }
    root["servers"] = std::move(servers);
    return writeJson(serversPath(), root);
}

BotsSnapshot loadBots() {
    BotsSnapshot snap;
    Json root;
    if (!readHeader(botsPath(), root, snap.updated, snap.updatedText)) {
        return snap;
    }
    snap.activeId = root["active"].str();
    for (const auto& j : root["presets"].items()) {
        BotPreset p;
        p.id = j["id"].str();
        p.name = j["name"].str();
        p.description = j["description"].str();
        p.active = j["active"].boolean(false);
        for (const auto& kv : j["values"].members()) {
            p.values.emplace_back(kv.first, kv.second.str());
        }
        if (!p.id.empty()) {
            snap.presets.push_back(std::move(p));
        }
    }
    snap.valid = true;
    return snap;
}

bool saveBots(const BotsSnapshot& snap) {
    const long long updated = snap.updated > 0 ? snap.updated : nowSeconds();
    Json root = baseObject(updated);
    root["active"] = snap.activeId;
    Json presets = Json::array();
    for (const auto& p : snap.presets) {
        Json j = Json::object();
        j["id"] = p.id;
        j["name"] = p.name;
        j["description"] = p.description;
        j["active"] = (p.id == snap.activeId) || p.active;
        Json values = Json::object();
        for (const auto& kv : p.values) {
            values[kv.first] = Json(kv.second);
        }
        j["values"] = std::move(values);
        presets.push(std::move(j));
    }
    root["presets"] = std::move(presets);
    return writeJson(botsPath(), root);
}

} // namespace alkuone::cache
