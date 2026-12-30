#pragma once

// Persistent offline cache on the SD card (sdmc:/switch/Alkuone/cache).
//
// Each file stores the cache format version, the app version and the time it
// was written. Entries from another app version or older than kMaxAgeSeconds
// are dropped; when the folder grows past kMaxBytes the oldest files go first.

#include "mcp.hpp"

#include <string>
#include <vector>

namespace alkuone::cache {

inline constexpr int kFormatVersion = 1;
inline constexpr long long kMaxBytes = 512 * 1024;         // whole cache folder
inline constexpr long long kMaxAgeSeconds = 7 * 24 * 3600; // one week

struct ShopSnapshot {
    bool valid = false;
    long long updated = 0;
    std::string updatedText; // "YYYY-MM-DD HH:MM"
    std::vector<ShopItem> items;
    int balance = -1;
    bool lockerKnown = false;
    std::vector<std::string> locker;
};

struct ServersSnapshot {
    bool valid = false;
    long long updated = 0;
    std::string updatedText;
    std::vector<GameServerInfo> servers;
};

const char* dirPath();
// Bytes used by the cache folder.
long long totalBytes();
// Drop stale entries (old format, other app version, older than kMaxAgeSeconds)
// and the oldest files while the folder is over kMaxBytes.
void purge();
// Remove every file of the cache folder (Repair > Clear cache).
void clear();

ShopSnapshot loadShop();
bool saveShop(const ShopSnapshot& snap);
ServersSnapshot loadServers();
bool saveServers(const ServersSnapshot& snap);

struct BotsSnapshot {
    bool valid = false;
    long long updated = 0;
    std::string updatedText;
    std::string activeId;
    std::vector<BotPreset> presets;
};

BotsSnapshot loadBots();
bool saveBots(const BotsSnapshot& snap);

} // namespace alkuone::cache
