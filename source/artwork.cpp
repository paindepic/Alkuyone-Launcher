#include "artwork.hpp"

#include "fsutil.hpp"
#include "http.hpp"
#include "paths.hpp"

#include <cstdio>
#include <cstdlib>
#include <vector>

namespace alkuone {
namespace {

constexpr const char* kArtworkBaseUrl =
    "https://raw.githubusercontent.com/paindepic/Alkuyone-Launcher/main/assets/keyart/";

const ArtworkSeason kSeasons[] = {
    { "ch1_s4",     "CHAPTER 1", "SEASON 4",            0x6D5BD0 },
    { "ch1_s5",     "CHAPTER 1", "SEASON 5",            0x6D5BD0 },
    { "ch1_s6",     "CHAPTER 1", "SEASON 6",            0x6D5BD0 },
    { "ch1_s7",     "CHAPTER 1", "SEASON 7",            0x5C7BD6 },
    { "ch1_s8",     "CHAPTER 1", "SEASON 8",            0x3F8F8A },
    { "ch1_s9",     "CHAPTER 1", "SEASON 9",            0x4E7BC9 },
    { "ch1_s10",    "CHAPTER 1", "SEASON X",            0x7B4FC9 },
    { "ch2_s1",     "CHAPTER 2", "SEASON 1",            0x2A7FC4 },
    { "ch2_s2",     "CHAPTER 2", "SEASON 2",            0x3A6FA8 },
    { "ch2_s3",     "CHAPTER 2", "SEASON 3",            0x2E8CB8 },
    { "ch2_s4",     "CHAPTER 2", "SEASON 4",            0x2F7D8F },
    { "ch2_s5",     "CHAPTER 2", "SEASON 5",            0x3C6E9E },
    { "ch2_remix",  "CHAPTER 2", "REMIX",               0x9A3FA8 },
    { "ch3_s1",     "CHAPTER 3", "SEASON 1",            0x8C5BD6 },
    { "ch3_s4",     "CHAPTER 3", "SEASON 4",            0x7C4AC4 },
    { "ch4_s1",     "CHAPTER 4", "SEASON 1",            0x4D9E6A },
    { "ch4_s3",     "CHAPTER 4", "SEASON 3",            0x3E8F6E },
    { "ch4_s4",     "CHAPTER 4", "SEASON 4",            0x8A6A2E },
    { "ch4_og",     "CHAPTER 4", "FORTNITE OG",         0x5A7F9E },
    { "ch5_s1",     "CHAPTER 5", "SEASON 1",            0x2E8F9E },
    { "ch5_s2",     "CHAPTER 5", "SEASON 2",            0xB06A3A },
    { "ch5_s3",     "CHAPTER 5", "SEASON 3",            0xC7742E },
    { "ch5_s4",     "CHAPTER 5", "SEASON 4",            0x3E7F6E },
    { "ch6_s1",     "CHAPTER 6", "SEASON 1",            0x2E9E9B },
    { "ch6_s2",     "CHAPTER 6", "SEASON 2",            0x2E8E7E },
    { "ch6_mini1",  "CHAPTER 6", "GALACTIC BATTLE",     0x4A6FC9 },
    { "ch6_s3",     "CHAPTER 6", "SEASON 3 · SUPER",    0x3E7FD6 },
    { "ch6_s4",     "CHAPTER 6", "SEASON 4",            0x8E4A6A },
    { "ch6_mini2",  "CHAPTER 6", "MINI SEASON 2",       0xB58A2E },
    { "ch7_s1",     "CHAPTER 7", "SEASON 1",            0xC24B5A },
    { "ch7_s2",     "CHAPTER 7", "SEASON 2",            0x4B6EC2 },
};

constexpr int kSeasonCount = static_cast<int>(sizeof(kSeasons) / sizeof(kSeasons[0]));
constexpr int kDefaultSeason = 6; // ch1_s10, version 10.40

struct VersionSeason {
    int major;
    int season;
};

const VersionSeason kVersionSeasons[] = {
    { 4, 0 },   { 5, 1 },   { 6, 2 },   { 7, 3 },   { 8, 4 },   { 9, 5 },   { 10, 6 },
    { 11, 7 },  { 12, 8 },  { 13, 9 },  { 14, 10 }, { 15, 11 }, { 19, 12 }, { 22, 13 },
    { 23, 14 }, { 25, 15 }, { 26, 16 }, { 27, 17 }, { 28, 18 }, { 29, 19 }, { 30, 20 },
    { 31, 21 }, { 32, 22 }, { 33, 23 }, { 34, 24 }, { 35, 25 }, { 36, 26 }, { 37, 27 },
    { 38, 28 }, { 39, 29 }, { 40, 30 },
};

bool isJpeg(const std::string& data) {
    return data.size() > 1024 && static_cast<unsigned char>(data[0]) == 0xFF &&
           static_cast<unsigned char>(data[1]) == 0xD8;
}

bool writeAtomic(const std::string& path, const std::string& data) {
    const std::string part = path + ".part";
    std::vector<unsigned char> bytes(data.begin(), data.end());
    if (!writeFileBytes(part, bytes)) {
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

bool fetchArtwork(const std::string& key, bool background) {
    const std::string path = artworkCachePath(key, background);
    if (fileExists(path)) {
        return true;
    }
    HttpResponse res = httpRequest("GET", artworkUrl(key, background), {}, {}, 900 * 1024, 20);
    if (!res.ok) {
        return false;
    }
    if (!isJpeg(res.body)) {
        return false;
    }
    return writeAtomic(path, res.body);
}

std::string failureMarker(const std::string& key) {
    return joinPath(kImageCacheDir, key + ".failed");
}

} // namespace

int artworkCount() {
    return kSeasonCount;
}

const ArtworkSeason& artworkAt(int index) {
    if (index < 0 || index >= kSeasonCount) {
        return kSeasons[kDefaultSeason];
    }
    return kSeasons[index];
}

int artworkDefaultIndex() {
    return kDefaultSeason;
}

int artworkIndexForVersion(const std::string& version) {
    const std::string v = trim(version);
    char* end = nullptr;
    const long major = std::strtol(v.c_str(), &end, 10);
    if (end == v.c_str() || major <= 0) {
        return kDefaultSeason;
    }
    for (const auto& entry : kVersionSeasons) {
        if (entry.major == major) {
            return entry.season;
        }
    }
    return kDefaultSeason;
}

const ArtworkSeason& artworkForVersion(const std::string& version) {
    return artworkAt(artworkIndexForVersion(version));
}

int artworkIndexForKey(const std::string& key) {
    for (int i = 0; i < kSeasonCount; ++i) {
        if (key == kSeasons[i].key) {
            return i;
        }
    }
    return -1;
}

std::string artworkCachePath(const std::string& key, bool background) {
    return joinPath(kImageCacheDir, key + (background ? ".bg.jpg" : ".jpg"));
}

std::string artworkUrl(const std::string& key, bool background) {
    return std::string(kArtworkBaseUrl) + (background ? "bg/" : "") + key + ".jpg";
}

bool artworkEnsureDir() {
    return ensureDir(kDataDir) && ensureDir(kImageCacheDir);
}

bool artworkCached(const std::string& key, bool background) {
    return fileExists(artworkCachePath(key, background));
}

bool artworkFailed(const std::string& key) {
    return fileExists(failureMarker(key));
}

void artworkDownloadMissing(int maxConsecutiveFailures, const std::function<bool()>& cancelled,
                            int& downloadedFiles, int& failedSeasons) {
    downloadedFiles = 0;
    failedSeasons = 0;
    if (!artworkEnsureDir()) {
        failedSeasons = kSeasonCount;
        return;
    }
    int consecutiveFailures = 0;
    for (int i = 0; i < kSeasonCount; ++i) {
        if (cancelled && cancelled()) {
            break;
        }
        const std::string key = kSeasons[i].key;
        const bool hasBg = artworkCached(key, true);
        const bool hasFull = artworkCached(key, false);
        if (hasBg && hasFull) {
            continue;
        }
        if (artworkFailed(key)) {
            continue;
        }
        bool ok = true;
        if (!hasBg && !fetchArtwork(key, true)) {
            ok = false;
        }
        if (ok && !hasFull && !fetchArtwork(key, false)) {
            ok = false;
        }
        if (!ok) {
            ++failedSeasons;
            ++consecutiveFailures;
            writeFile(failureMarker(key), "failed\n");
            if (maxConsecutiveFailures > 0 && consecutiveFailures >= maxConsecutiveFailures) {
                break;
            }
            continue;
        }
        consecutiveFailures = 0;
        downloadedFiles += (hasBg ? 0 : 1) + (hasFull ? 0 : 1);
    }
}

} // namespace alkuone
