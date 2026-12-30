#include "whatsnew.hpp"

namespace alkuone::whatsnew {

const std::vector<std::string>& currentNotes() {
    static const std::vector<std::string> notes = {
        "One-button Play: a single press checks the profile, installs missing patches, starts the local game server when Start with Play is on, then launches Fortnite. A progress bar shows the current step, and Cancel stops the sequence cleanly. If a step fails, the card names the step and what to do, and the button goes back to PLAY.",
        "Quick resume: the last used profile stays on the Play page with its name, last game date and a Play again button that switches to it and starts the sequence directly.",
        "Account security: profiles.json stores a salted SHA-256 fingerprint instead of the plain password, config.ini no longer writes any password. A custom password is only asked at launch when needed, stays in RAM for the session and is never written to the log. Older v1 profiles are migrated on first start.",
        "Finishing: lighter page transitions (slide, lift and fade), discreet navigation tones generated on the console with a Navigation sounds switch in Settings, and Start with Play on the Game server page.",
    };
    return notes;
}

} // namespace alkuone::whatsnew
