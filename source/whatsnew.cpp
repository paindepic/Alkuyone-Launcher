#include "whatsnew.hpp"

namespace alkuone::whatsnew {

const std::vector<std::string>& currentNotes() {
    static const std::vector<std::string> notes = {
        "The launcher reads the latest GitHub release at startup and offers the update with its release notes.",
        "An update checks its size and SHA-256 before replacing the NRO; a mismatch leaves the current version untouched.",
        "New Backend setup page: three steps, the address to use on the Switch, a live connection test and one-press slot fill.",
        "New What's new page, open from the + quick menu or from Info.",
        "The Fortnite version list marks the installed version and the latest official build, with the size of each patch set.",
    };
    return notes;
}

} // namespace alkuone::whatsnew
