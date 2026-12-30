#include "whatsnew.hpp"

namespace alkuone::whatsnew {

const std::vector<std::string>& currentNotes() {
    static const std::vector<std::string> notes = {
        "Backend slot health in the background: latency next to each slot, and the fastest online slot is picked at startup when Fastest backend is on.",
        "New Key art manager: background download of missing key art with visible progress, resume after a Wi-Fi drop, no duplicates, cache size in MB and Clear cache.",
        "New Diagnostics page: launcher and firmware version, SD card space, IP address and signal, average frame time, last network error and one-button log export.",
        "Settings adds the Fastest backend switch; Profile links to the Key art manager and Info links to Diagnostics.",
    };
    return notes;
}

} // namespace alkuone::whatsnew
