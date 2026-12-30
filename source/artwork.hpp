#pragma once

// Official Fortnite season key art catalog and SD-card cache.
//
// The JPEGs are not part of the binary: they are downloaded in the background
// into sdmc:/switch/Alkuone/data/images and reused from there. A file counts as
// cached only when it is a complete JPEG (SOI header and EOI footer); broken or
// truncated files are downloaded again. A season answered with HTTP 404 leaves
// an .unavailable marker so it is not requested on every pass.

#include <functional>
#include <string>

namespace alkuone {

struct ArtworkSeason {
    const char* key;    // stable cache name, e.g. "ch1_s10"
    const char* kicker; // "CHAPTER 1"
    const char* title;  // "SEASON X"
    unsigned int tint;  // 0xRRGGBB fallback colour when the image is absent
};

struct ArtworkStats {
    int seasons = 0;     // catalog size (31)
    int cached = 0;      // seasons with both files complete and valid
    int missing = 0;     // seasons still downloadable
    int unavailable = 0; // seasons answered with HTTP 404
    long long bytes = 0; // bytes used by the key art files in the cache folder
};

struct ArtworkRunResult {
    int total = 0;
    int done = 0;            // seasons handled in this pass
    int downloadedFiles = 0; // files written (no duplicates: valid files are skipped)
    int unavailable = 0;     // seasons answered with HTTP 404 in this pass
    bool interrupted = false; // network error or cancel; remaining files stay missing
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
// GitHub raw URL used for the download.
std::string artworkUrl(const std::string& key, bool background);

bool artworkEnsureDir();
// True when the cached file exists and is a complete JPEG.
bool artworkCached(const std::string& key, bool background = true);

// Cache inventory: complete seasons, missing seasons and folder size.
ArtworkStats artworkStats();
// Remove every cached key art file (.jpg, .part, .unavailable).
void artworkClearCache();

// Downloads the missing key art files into the SD-card cache. Valid files are
// skipped, interrupted passes stop on the first network error without marking
// anything unavailable, so the next pass resumes where it stopped. progress is
// called with (seasonsDone, seasonsTotal) after each season.
void artworkDownloadMissing(const std::function<bool()>& cancelled,
                            const std::function<void(int, int)>& progress, ArtworkRunResult& out);

} // namespace alkuone
