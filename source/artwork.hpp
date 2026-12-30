#pragma once

// Official Fortnite season key art catalog and SD-card cache.
//
// The JPEGs are not part of the binary: they are downloaded once on first
// launch into sdmc:/switch/Alkuone/data/images and reused from there. A failed
// season leaves a .failed marker so it is never retried in a loop.

#include <functional>
#include <string>

namespace alkuone {

struct ArtworkSeason {
    const char* key;    // stable cache name, e.g. "ch1_s10"
    const char* kicker; // "CHAPTER 1"
    const char* title;  // "SEASON X"
    unsigned int tint;  // 0xRRGGBB fallback colour when the image is absent
};

int artworkCount();
const ArtworkSeason& artworkAt(int index);

// Season shown by default (10.40 / Season X) and for "all versions".
int artworkDefaultIndex();

// Season matching a Fortnite version ("10.40", "4.3.0", ...). Unknown or
// "all" returns the default season.
int artworkIndexForVersion(const std::string& version);
const ArtworkSeason& artworkForVersion(const std::string& version);

// Season matching a cached key ("ch1_s10"); -1 when unknown.
int artworkIndexForKey(const std::string& key);

// Stable SD-card cache path for the blurred background (320x180) or the
// official crisp key art (1600x900).
std::string artworkCachePath(const std::string& key, bool background);
// GitHub raw URL used for the first-launch download.
std::string artworkUrl(const std::string& key, bool background);

bool artworkEnsureDir();
bool artworkCached(const std::string& key, bool background = true);
bool artworkFailed(const std::string& key);

// Downloads the missing seasons into the SD-card cache. Seasons already
// cached or marked failed are skipped, and the pass stops after
// maxConsecutiveFailures failed seasons in a row. `cancelled` is polled
// between files. Fills downloadedFiles and failedSeasons.
void artworkDownloadMissing(int maxConsecutiveFailures, const std::function<bool()>& cancelled,
                            int& downloadedFiles, int& failedSeasons);

} // namespace alkuone
