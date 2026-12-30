#pragma once

#include <string>
#include <vector>

namespace alkuone::whatsnew {

// Short, player-facing notes of the installed version, shown on the What's new
// page (opened from the + quick menu and from Info).
const std::vector<std::string>& currentNotes();

} // namespace alkuone::whatsnew
