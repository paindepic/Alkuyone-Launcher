#pragma once

#include "config.hpp"

#include <functional>
#include <string>

namespace alkuone {

struct OtaCheck {
    bool configured = false; // otaRepo is set
    bool reachable = false;  // version file downloaded and parsed
    bool newer = false;      // remote version > current version
    std::string remoteVersion;
    std::string sha256;      // optional SHA-256 of the NRO release asset
    std::string error;
};

// Compare dotted numeric versions: <0, 0, >0.
int compareVersions(const std::string& a, const std::string& b);

// Current app version (compiled in).
const std::string& currentVersion();

// Fetch <otaRepo>/main/version:
//   line 1: version (e.g. 0.1.0)
//   line 2: SHA-256 of the Alkuone.nro release asset (optional)
OtaCheck otaCheck(const Config& cfg);

// Download the latest release asset Alkuone.nro, verify it, and replace the running NRO.
// selfPath is the NRO currently running (sdmc:/.../Alkuone.nro).
bool otaInstall(const Config& cfg, const std::string& expectedSha, const std::string& selfPath,
                std::string& error, const std::function<void(double)>& progress = nullptr);

} // namespace alkuone
