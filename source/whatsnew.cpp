#include "whatsnew.hpp"

namespace alkuone::whatsnew {

const std::vector<std::string>& currentNotes() {
    static const std::vector<std::string> notes = {
        "Self check page: one button runs 11 checks (SD card write, key art presence and integrity, backend health, catalog, balance, locker, game servers, console clock, config file, GitHub update source, free space). Each check shows OK or FAIL and a line that says what to do.",
        "First-run wizard in 3 steps: choose a backend found on the network or type its address, test the connection, then finish. It only appears when no backend slot is saved, and can be reopened from the quick menu or search (Setup wizard).",
        "Repair page: one-button repair (reset the configuration, re-download missing key art, clear the caches) and the three actions separately. Every deletion asks for confirmation.",
        "Cleanliness: log rotation capped at 2 files of 256 KB, readable error codes in the log (E-NET-xx, E-CFG-xx, E-SD-xx, E-ART-xx, E-CACHE-xx, E-OTA-xx, E-TIME-xx), dead code and TODO removed.",
    };
    return notes;
}

} // namespace alkuone::whatsnew
