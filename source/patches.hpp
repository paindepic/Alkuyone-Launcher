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
    bool cmdline = false;  // UECommandLine.txt configured for the active mode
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

// One FortPatcher-NX version and the IPS files (build IDs) that go with it.
struct PatchVersion {
    std::string version;
    std::vector<std::string> files;
};

// True when the core option is set to the official Epic Games servers.
bool isEpicMode(const Config& cfg);

// FortPatcher-NX versions bundled in romfs (from romfs:/patches_versions.txt).
const std::vector<PatchVersion>& availablePatchVersions();

// Latest Fortnite version in the bundled version list (e.g. "40.40").
std::string latestPatchVersion();

// FortPatcher-NX patch version currently installed on the SD card: "all" when
// every bundled IPS file is installed, a version string (e.g. "10.40"), or
// empty when no patch set is installed.
std::string installedPatchVersion();

// Approximate size in bytes of the IPS files installed for a version ("all" or
// empty = every bundled IPS file). Used for the size shown on the version list.
long long patchVersionSizeBytes(const std::string& version);

// "Toutes versions" when patchVersion is "all"/empty, else the version string.
std::string selectedPatchLabel(const Config& cfg);

std::string effectiveUsername(const Config& cfg);
std::string effectivePassword(const Config& cfg);
std::string buildCommandLine(const Config& cfg);
std::string buildEpicCommandLine(const Config& cfg, const std::string& exchangeCode);

// Local private-server mode: every patch needed to redirect Fortnite to the Reboot backend.
InstallOutcome installAll(const Config& cfg);

// Official Epic mode: Fortnite NSO patches only, hosts / CA / NIFM redirections removed,
// UECommandLine.txt set for the official servers. exchangeCode may be empty (prepared, not ready).
InstallOutcome installEpic(const Config& cfg, const std::string& exchangeCode);

// Install only the hosts redirection (used when the server IP changes).
bool installHosts(const std::string& serverIp, std::string& error);
// Remove the Alkuone redirection block from every hosts file.
bool removeHosts(std::string& error);
// Install only UECommandLine.txt (used when the account changes) in local mode.
bool installCommandLine(const Config& cfg, std::string& error);

PatchStatus checkStatus(const Config& cfg);

// Remove every Alkuone patch and restore the original UECommandLine.txt and hosts files.
std::vector<std::string> restoreAll();

} // namespace alkuone
