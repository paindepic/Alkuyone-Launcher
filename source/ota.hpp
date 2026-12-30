#pragma once

#include "config.hpp"

#include <functional>
#include <string>

namespace alkuone {

// Latest published GitHub release of the OTA repository (drafts skipped, the
// highest version wins, prereleases included).
struct OtaCheck {
    bool configured = false; // otaRepo is set
    bool reachable = false;  // GitHub release list read and parsed
    bool newer = false;      // remote version > current version
    std::string remoteVersion;
    std::string notes;          // release body (markdown text, shown as-is)
    std::string downloadUrl;    // browser_download_url of the Alkuone.nro asset
    std::string sha256;         // asset digest "sha256:<64 hex>" without prefix
    long long size = 0;         // asset size in bytes
    std::string error;
};

// Compare dotted numeric versions: <0, 0, >0.
int compareVersions(const std::string& a, const std::string& b);

// Current app version (compiled in).
const std::string& currentVersion();

// Read the GitHub releases of <otaRepo> and pick the highest version.
OtaCheck otaCheck(const Config& cfg);

// Download the release asset to <selfPath>.part, check its size, NRO header and
// SHA-256, then replace selfPath atomically (old file kept as .bak). On any
// failure the running NRO is left untouched and error says why.
bool otaInstall(const std::string& downloadUrl, const std::string& expectedSha, long long expectedSize,
                const std::string& selfPath, std::string& error,
                const std::function<void(double)>& progress = nullptr);

} // namespace alkuone
