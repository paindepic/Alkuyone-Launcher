#include "whatsnew.hpp"

namespace alkuone::whatsnew {

const std::vector<std::string>& currentNotes() {
    static const std::vector<std::string> notes = {
        "Local API: the console exposes a small HTTP API on the local network (Settings > Local API, address and on/off switch shown in Settings). Another device on the same Wi-Fi reads the console state with GET /api/status (version, active profile, game server state, V-Bucks balance, shop catalog) and starts a game with POST /api/launch. When the Local API is off, every request answers HTTP 403 with a clear message that says how to turn it on.",
        "Players & friends: a new page lists the players online on the backend with their name, state (online, in lobby, in match, away) and level, with a Refresh players button and clean empty states when the backend route is missing or the console is offline.",
        "Screenshot gallery: Capture screenshot takes a picture of the current screen and saves it as a JPEG on the SD card (sdmc:/switch/Alkuone/screenshots). The gallery shows thumbnails and a large preview, and deletes a capture only after confirmation.",
        "Finishing: same Graphite style on the new pages, English text checked, no TODO, README with the full API contract (backend routes and the new console Local API), CHANGELOG and docs updated.",
    };
    return notes;
}

} // namespace alkuone::whatsnew
