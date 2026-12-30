#pragma once

// Backup and restore (v1.2.0): one dated file on the SD card holds the
// configuration (config.ini), the player profiles (profiles.json) and the
// caches (offline app cache + downloaded key art). The app version that made
// the backup is written in the file; a backup from a newer version is refused.
// File work is blocking (key art can be several MB): call from a worker thread.

#include <string>
#include <vector>

namespace alkuone::backup {

inline constexpr const char* kDir = "sdmc:/switch/Alkuone/backup";
inline constexpr const char* kExtension = ".alb";
inline constexpr const char* kMagic = "ALKUONE-BACKUP 1";
// Refuse files larger than this (protects RAM on the console).
inline constexpr long long kMaxBytes = 128LL * 1024 * 1024;

struct BackupInfo {
    std::string path;
    std::string name;
    std::string appVersion;
    long long created = 0;
    long long bytes = 0;
    int profiles = 0;
    int cacheFiles = 0;
    int keyartFiles = 0;
    bool hasConfig = false;
    bool hasProfiles = false;
};

struct ExportResult {
    bool ok = false;
    std::string path;
    std::string error;
};

struct RestoreResult {
    bool ok = false;
    std::string error;
    std::string summary;
};

// -1 when a < b, 0 when equal, 1 when a > b (numeric major.minor.patch).
int compareVersions(const std::string& a, const std::string& b);
// True when `version` is newer than the running app version.
bool isNewerVersion(const std::string& version);
// Refusal message for a backup made by a newer Alkuone.
std::string newerMessage(const std::string& version);

// Saved backups, newest first. Reads only the header of each file.
std::vector<BackupInfo> list();
// Writes config.ini, profiles.json, app cache and key art in one dated file
// (sdmc:/switch/Alkuone/backup/alkuone-backup-YYYYMMDD-HHMMSS.alb).
ExportResult exportNow();
// Restores a backup: config.ini and profiles.json are replaced, the app cache
// and the key art cache are replaced by the ones in the backup.
RestoreResult restore(const BackupInfo& info);

} // namespace alkuone::backup
