#include "whatsnew.hpp"

namespace alkuone::whatsnew {

const std::vector<std::string>& currentNotes() {
    static const std::vector<std::string> notes = {
        "Player profiles: several local accounts saved on the SD card (name, avatar, basic stats), quick switch from the account chip on the Play page, create and delete with confirmation. The active profile is the account written to the game command line, so the backend uses it at launch.",
        "Game server page: state (stopped, starting, online, error), Start, Stop and Restart in one button, server port picker (1024-65535) and connected players shown live. The state is polled in the background every 2 seconds, so the UI stays fluid and updates by itself.",
        "Bot presets page: browse the difficulty preset files exposed by the backend, read each preset's main values, apply one and see which one is active. The backend keeps the applied preset for the next match launch, and the list is cached for offline reading.",
        "Finishing: same Graphite style, English text checked, clean empty states when the backend does not provide the new routes, dead code removed. Backend contract: /api/game-server/status, /start, /stop, /restart and /api/bots/presets, /api/bots/presets/apply.",
    };
    return notes;
}

} // namespace alkuone::whatsnew
