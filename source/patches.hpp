#pragma once

#include "config.hpp"

#include <string>
#include <vector>

namespace alkuone {

struct PatchStatus {
    bool fortnite = false; // Fortnite NSO patches (FortPatcher-NX set) installed
    bool ca = false;       // ssl sysmodule CA verification bypass installed
    bool nifm = false;     // nifm connection test bypass installed
    bool hosts = false;    // Atmosphere hosts redirection active for serverIp
    bool cmdline = false;  // UECommandLine.txt configured for serverIp/account
    int fortniteExpected = 0;
    int caExpected = 0;
    int nifmExpected = 0;
};

struct InstallOutcome {
    bool ok = false;
    int fortniteIps = 0;
    int caIps = 0;
    int nifmIps = 0;
    std::vector<std::string> log;
};

std::string effectiveUsername(const Config& cfg);
std::string effectivePassword(const Config& cfg);
std::string buildCommandLine(const Config& cfg);

// Install every patch needed to redirect Fortnite to the local Reboot server:
//  - Fortnite NSO patches for every bundled version (NIFM + PC save name)
//  - ssl sysmodule CA verification bypass (Atmosphere exefs patch)
//  - nifm connection test bypass (Atmosphere exefs patch)
//  - Atmosphere hosts redirection to cfg.serverIp
//  - UECommandLine.txt with the Reboot auth arguments
InstallOutcome installAll(const Config& cfg);

// Install only the hosts redirection (used when the server IP changes).
bool installHosts(const std::string& serverIp, std::string& error);
// Install only UECommandLine.txt (used when the account changes).
bool installCommandLine(const Config& cfg, std::string& error);

PatchStatus checkStatus(const Config& cfg);

// Remove every Alkuone patch and restore the original UECommandLine.txt and hosts files.
std::vector<std::string> restoreAll();

} // namespace alkuone
