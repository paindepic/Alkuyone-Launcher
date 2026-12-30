#include "whatsnew.hpp"

namespace alkuone::whatsnew {

const std::vector<std::string>& currentNotes() {
    static const std::vector<std::string> notes = {
        "Measured speed: startup to the usable screen, open time of every page and memory at rest are shown on Diagnostics.",
        "Full offline mode: cached key art, last known shop and locker, cached game servers, with the update date and an Offline, showing cached data banner. No empty pages, no endless spinner.",
        "Network robustness: every request has a maximum delay, GET requests retry once on a transient failure, and a network error never closes the launcher.",
        "Clean SD cache: version and date on every cache file, automatic purge when a file is too old or the cache is too big, total cache size on Diagnostics.",
    };
    return notes;
}

} // namespace alkuone::whatsnew
