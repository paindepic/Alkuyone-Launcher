#pragma once

// Self check: a fixed series of independent checks (SD card write, key art,
// backend contract routes, console clock, config file, GitHub update source,
// free space). Each check gives OK, FAIL or SKIPPED (network checks that
// cannot run: offline, Epic mode, no backend reachable), a detail line and,
// when it fails, one action line that says what to do. Blocking (network
// calls with bounded timeouts): call from a worker thread.

#include "config.hpp"

#include <string>
#include <vector>

namespace alkuone::selfcheck {

// Minimum free space on the SD card.
inline constexpr long long kMinFreeBytes = 100LL * 1024 * 1024; // 100 MB
// Clock below this date (2024-01-01 UTC) counts as not set.
inline constexpr long long kMinValidEpoch = 1704067200LL;

struct CheckResult {
    std::string code;   // readable error code (E-...), logged on failure
    std::string title;  // e.g. "SD card write"
    bool ok = false;
    bool skipped = false; // network check that could not run (not a failure)
    std::string detail; // what was checked and what answered
    std::string action; // what to do when it fails (empty when OK or skipped)
};

std::vector<CheckResult> runAll(const Config& cfg);

} // namespace alkuone::selfcheck
