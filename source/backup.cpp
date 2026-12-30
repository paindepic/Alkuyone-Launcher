#include "backup.hpp"

#include "cache.hpp"
#include "fsutil.hpp"
#include "json.hpp"
#include "paths.hpp"
#include "profiles.hpp"
#include "version.hpp"

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <string>
#include <vector>

namespace alkuone::backup {
namespace {

struct FileEntry {
    std::string rel; // path relative to sdmc:/switch/Alkuone
    std::string data;
};

bool atomicWrite(const std::string& path, const std::string& data) {
    const std::string part = path + ".part";
    if (!writeFile(part, data)) {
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

std::string timestampName(std::time_t now) {
    std::tm tmBuf{};
    localtime_r(&now, &tmBuf);
    char buf[40];
    std::snprintf(buf, sizeof(buf), "alkuone-backup-%04d%02d%02d-%02d%02d%02d", tmBuf.tm_year + 1900,
                  tmBuf.tm_mon + 1, tmBuf.tm_mday, tmBuf.tm_hour, tmBuf.tm_min, tmBuf.tm_sec);
    return buf;
}

// Relative path accepted in a backup: the two data files and the two cache
// folders only, never an absolute path or a parent directory.
bool allowedPath(const std::string& rel) {
    if (rel == "config.ini" || rel == "profiles.json") {
        return true;
    }
    const bool inCache = startsWith(rel, "cache/");
    const bool inImages = startsWith(rel, "data/images/");
    if (!inCache && !inImages) {
        return false;
    }
    const size_t slash = rel.find('/');
    const std::string name = slash == std::string::npos ? std::string() : rel.substr(slash + 1);
    if (name.empty() || name == "." || name == ".." || name.find('/') != std::string::npos ||
        name.find('\\') != std::string::npos || name.find("..") != std::string::npos) {
        return false;
    }
    return true;
}

std::string targetPath(const std::string& rel) {
    if (rel == "config.ini") {
        return kConfigPath;
    }
    if (rel == "profiles.json") {
        return profilesPath();
    }
    if (startsWith(rel, "cache/")) {
        return joinPath(cache::dirPath(), rel.substr(6));
    }
    return joinPath(kImageCacheDir, rel.substr(12));
}

bool readMeta(const std::string& path, BackupInfo* out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return false;
    }
    std::string magic;
    std::string line;
    if (!std::getline(in, magic) || !std::getline(in, line)) {
        return false;
    }
    if (!magic.empty() && magic.back() == '\r') {
        magic.pop_back();
    }
    if (!line.empty() && line.back() == '\r') {
        line.pop_back();
    }
    if (magic != kMagic) {
        return false;
    }
    Json meta;
    if (!Json::parse(line, meta)) {
        return false;
    }
    const std::string app = meta["app"].str();
    if (app.empty()) {
        return false;
    }
    if (out != nullptr) {
        out->path = path;
        out->name = baseName(path);
        out->appVersion = app;
        out->created = static_cast<long long>(meta["created"].number(0.0));
        out->bytes = fileSize(path);
        out->profiles = meta["profiles"].integer(0);
        out->cacheFiles = meta["cache_files"].integer(0);
        out->keyartFiles = meta["keyart_files"].integer(0);
        out->hasConfig = meta["config"].boolean(false);
        out->hasProfiles = meta["profiles_file"].boolean(false);
    }
    return true;
}

int versionPart(const std::string& text, size_t index) {
    size_t pos = 0;
    for (size_t i = 0; i < index; ++i) {
        pos = text.find('.', pos);
        if (pos == std::string::npos) {
            return 0;
        }
        ++pos;
    }
    int value = 0;
    while (pos < text.size() && text[pos] >= '0' && text[pos] <= '9') {
        value = value * 10 + (text[pos] - '0');
        ++pos;
    }
    return value;
}

void cacheNames(const std::string& dir, const std::string& ext, std::vector<FileEntry>& out, const std::string& prefix) {
    for (const auto& name : listDir(dir)) {
        if (!endsWith(toLower(name), ext)) {
            continue;
        }
        std::string data;
        if (readFile(joinPath(dir, name), data)) {
            out.push_back(FileEntry{prefix + name, std::move(data)});
        }
    }
}

} // namespace

int compareVersions(const std::string& a, const std::string& b) {
    for (size_t i = 0; i < 3; ++i) {
        const int pa = versionPart(a, i);
        const int pb = versionPart(b, i);
        if (pa != pb) {
            return pa < pb ? -1 : 1;
        }
    }
    return 0;
}

bool isNewerVersion(const std::string& version) {
    return compareVersions(version, kAppVersion) > 0;
}

std::string newerMessage(const std::string& version) {
    return "This backup was made with Alkuone " + version + ", newer than this version (" + kAppVersion +
           "). Update Alkuone, then restore this backup.";
}

std::vector<BackupInfo> list() {
    std::vector<BackupInfo> out;
    if (!dirExists(kDir)) {
        return out;
    }
    for (const auto& name : listDir(kDir)) {
        if (!startsWith(name, "alkuone-backup-") || !endsWith(toLower(name), kExtension)) {
            continue;
        }
        BackupInfo info;
        if (readMeta(joinPath(kDir, name), &info)) {
            out.push_back(std::move(info));
        }
    }
    // Newest first, whatever order the SD card returns.
    std::sort(out.begin(), out.end(), [](const BackupInfo& a, const BackupInfo& b) {
        if (a.created != b.created) {
            return a.created > b.created;
        }
        return a.name > b.name;
    });
    return out;
}

ExportResult exportNow() {
    ExportResult res;
    if (!ensureDir(kDir)) {
        res.error = "Cannot create sdmc:/switch/Alkuone/backup on the SD card.";
        return res;
    }
    std::vector<FileEntry> files;
    std::string data;
    if (fileExists(kConfigPath) && readFile(kConfigPath, data)) {
        files.push_back(FileEntry{"config.ini", std::move(data)});
    }
    if (fileExists(profilesPath()) && readFile(profilesPath(), data)) {
        files.push_back(FileEntry{"profiles.json", std::move(data)});
    }
    std::vector<FileEntry> cacheFiles;
    cacheNames(cache::dirPath(), ".json", cacheFiles, "cache/");
    std::vector<FileEntry> keyartFiles;
    cacheNames(kImageCacheDir, ".jpg", keyartFiles, "data/images/");

    int profileCount = 0;
    bool hasProfiles = false;
    for (const auto& f : files) {
        if (f.rel == "profiles.json") {
            hasProfiles = true;
            Json store;
            if (Json::parse(f.data, store)) {
                profileCount = static_cast<int>(store["profiles"].items().size());
            }
        }
    }
    const int cacheCount = static_cast<int>(cacheFiles.size());
    const int keyartCount = static_cast<int>(keyartFiles.size());
    for (auto& f : cacheFiles) {
        files.push_back(std::move(f));
    }
    for (auto& f : keyartFiles) {
        files.push_back(std::move(f));
    }

    const long long now = static_cast<long long>(std::time(nullptr));
    Json meta = Json::object();
    meta["app"] = kAppVersion;
    meta["created"] = static_cast<double>(now);
    meta["profiles"] = profileCount;
    meta["cache_files"] = cacheCount;
    meta["keyart_files"] = keyartCount;
    meta["config"] = fileExists(kConfigPath);
    meta["profiles_file"] = hasProfiles;
    Json listJson = Json::array();
    for (const auto& f : files) {
        Json j = Json::object();
        j["path"] = f.rel;
        j["size"] = static_cast<double>(f.data.size());
        listJson.push(j);
    }
    meta["files"] = listJson;

    std::string out = std::string(kMagic) + "\n" + meta.dump() + "\n";
    for (const auto& f : files) {
        out += f.data;
    }

    const std::string base = timestampName(static_cast<std::time_t>(now));
    std::string name = base + kExtension;
    for (int n = 2; fileExists(joinPath(kDir, name)) && n < 100; ++n) {
        name = base + "-" + std::to_string(n) + kExtension;
    }
    const std::string path = joinPath(kDir, name);
    if (!atomicWrite(path, out)) {
        res.error = "Cannot write " + path + " on the SD card.";
        return res;
    }
    res.ok = true;
    res.path = path;
    return res;
}

RestoreResult restore(const BackupInfo& info) {
    RestoreResult res;
    if (isNewerVersion(info.appVersion)) {
        res.error = newerMessage(info.appVersion);
        return res;
    }
    const long long size = fileSize(info.path);
    if (size < 0) {
        res.error = "Cannot read " + info.path + ".";
        return res;
    }
    if (size > kMaxBytes) {
        res.error = "This backup is too large to restore (maximum 128 MB).";
        return res;
    }
    std::string raw;
    if (!readFile(info.path, raw)) {
        res.error = "Cannot read " + info.path + ".";
        return res;
    }
    const size_t nl1 = raw.find('\n');
    if (nl1 == std::string::npos || raw.compare(0, nl1, kMagic) != 0) {
        res.error = "This file is not an Alkuone backup or it is damaged.";
        return res;
    }
    const size_t metaStart = nl1 + 1;
    const size_t nl2 = raw.find('\n', metaStart);
    if (nl2 == std::string::npos) {
        res.error = "This backup file is damaged (missing header).";
        return res;
    }
    Json meta;
    if (!Json::parse(raw.substr(metaStart, nl2 - metaStart), meta)) {
        res.error = "This backup file is damaged (invalid header).";
        return res;
    }
    const std::string app = meta["app"].str();
    if (app.empty()) {
        res.error = "This backup file is damaged (no app version).";
        return res;
    }
    if (isNewerVersion(app)) {
        res.error = newerMessage(app);
        return res;
    }

    struct Pending {
        std::string rel;
        std::string data;
    };
    std::vector<Pending> pending;
    size_t offset = nl2 + 1;
    int cacheCount = 0;
    int keyartCount = 0;
    int profileCount = 0;
    bool hasConfig = false;
    bool hasProfiles = false;
    for (const auto& entry : meta["files"].items()) {
        const std::string rel = entry["path"].str();
        const long long len = static_cast<long long>(entry["size"].number(-1.0));
        if (!allowedPath(rel) || len < 0 || static_cast<size_t>(len) > raw.size() - offset) {
            res.error = "This backup file is damaged (bad file entry).";
            return res;
        }
        Pending p;
        p.rel = rel;
        p.data = raw.substr(offset, static_cast<size_t>(len));
        offset += static_cast<size_t>(len);
        if (rel == "config.ini") {
            hasConfig = true;
        } else if (rel == "profiles.json") {
            hasProfiles = true;
            Json store;
            if (Json::parse(p.data, store)) {
                profileCount = static_cast<int>(store["profiles"].items().size());
            }
        } else if (startsWith(rel, "cache/")) {
            ++cacheCount;
        } else {
            ++keyartCount;
        }
        pending.push_back(std::move(p));
    }

    // Replace the two cache folders first, then write the files.
    for (const auto& name : listDir(cache::dirPath())) {
        removeFile(joinPath(cache::dirPath(), name));
    }
    for (const auto& name : listDir(kImageCacheDir)) {
        const std::string low = toLower(name);
        if (endsWith(low, ".jpg") || endsWith(low, ".part") || endsWith(low, ".unavailable")) {
            removeFile(joinPath(kImageCacheDir, name));
        }
    }
    if (cacheCount > 0 && !ensureDir(cache::dirPath())) {
        res.error = "Cannot write the cache folder on the SD card.";
        return res;
    }
    if (keyartCount > 0 && !ensureDir(kImageCacheDir)) {
        res.error = "Cannot write the key art folder on the SD card.";
        return res;
    }
    for (const auto& p : pending) {
        const std::string target = targetPath(p.rel);
        const bool direct = p.rel == "config.ini" || p.rel == "profiles.json";
        const bool ok = direct ? atomicWrite(target, p.data) : writeFile(target, p.data);
        if (!ok) {
            res.error = "Cannot write " + target + " on the SD card.";
            return res;
        }
    }

    res.summary = std::to_string(profileCount) + (profileCount == 1 ? " profile" : " profiles");
    if (hasConfig) {
        res.summary += ", config.ini";
    }
    if (hasProfiles) {
        res.summary += ", profiles.json";
    }
    res.summary += ", " + std::to_string(cacheCount) + " cache file(s), " + std::to_string(keyartCount) + " key art file(s)";
    res.ok = true;
    return res;
}

} // namespace alkuone::backup
