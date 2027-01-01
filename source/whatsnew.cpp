#include "whatsnew.hpp"

namespace alkuone::whatsnew {

const std::vector<std::string>& currentNotes() {
    static const std::vector<std::string> notes = {
        "Startup fix: background tasks (local API server, key art download, LAN scan, slot checks, Epic sign-in, OTA install, game server, self check, backup) were started with std::thread(...).detach(). The Switch C library does not implement pthread_detach (it returns ENOSYS), so detach() threw an exception and the thread object's destructor stopped the launcher right after the thread was created. These tasks now use a small helper that joins finished threads through the normal path.",
        "Background tasks: Epic sign-in, OTA installation and the LAN scan now run on their own thread instead of the shared background worker, so page refreshes and backend probes no longer wait behind a long sign-in, download or scan. The JSON reader now refuses documents nested more than 64 levels deep, which protects the launcher from a corrupted or hostile response.",
        "Startup fix (root cause): sound initialization called audoutOpenAudioOut with a 128-byte stack buffer while libnx and the audio service use a 256-byte device name. The write past the buffer erased the caller's saved registers and locals, which stopped the launcher right after sound startup. Navigation sounds now use the default audio output that audoutInitialize() already opens, with no second open and no small buffer on the stack.",
        "Startup fix: the \"Sound: output ready/off\" line no longer builds a temporary string with a hand-rolled buffer and a sized delete; it uses a plain literal, removing the heap operation that corrupted the allocator and stopped the launcher right after sound::init.",
        "Startup trace fix: each step of sdmc:/switch/Alkuone/startup_trace.txt is now closed right after it is written, so the last line is not lost when the launcher stops. Send this file with alkuone.log.",
        "Startup trace: from the first line of the program to the first frame, Alkuone writes sdmc:/switch/Alkuone/startup_trace.txt with direct file writes (no memory allocation, no stdio), so the last line shows the exact step reached if the launcher stops on 1.3.x. Send this file with alkuone.log.",
        "Startup fix: navigation sounds no longer start a worker thread; each tone is given to the Switch audio output from the interface thread and the interface never waits on sound. The startup step that failed is logged (Startup: sound then Sound: output ready or off).",
        "Startup fix: the theme and the framebuffer bind lists are recorded again from the start of the static deko3d command memory on each theme change instead of being appended to its fixed 4 KB chunk, and each startup step is now written to alkuone.log.",
        "Fortnite build detection: a network scan reads the Fortnite version served by each backend (health, game servers API, game server status, /fortnite/api/version) and shows it on the server card, in the scan log and in the connection test. LAN game servers take the version of their backend, and a scan fetches the game servers right away.",
        "Themes and text sizes: Settings has a Theme row (Graphite dark or Daylight light) and a Text size row (Normal, Large, Very large for reading on a TV). The choice is saved in config.ini and applied at startup before the first frame, without a flash of the other theme. Every page, dialog and custom panel follows the active theme, including the wordmark.",
        "Backup and restore: a new Backup and restore page (Settings, quick menu, search) exports config.ini, profiles.json and the caches in one dated file in sdmc:/switch/Alkuone/backup/ and lists every backup on the SD card. Restore asks for confirmation with the exact list of what is replaced, notes the Alkuone version in the file, and refuses a backup made by a newer version with a clear message. Export and restore run on a worker thread.",
        "Safer first start: a short welcome page shows in three lines what Alkuone does, with a Skip button, before the existing account wizard. The page is shown once and never comes back after Continue or Skip.",
        "Quality: Self check now works without a backend: network checks that cannot run (backend unreachable, Epic mode, offline, missing repository) are marked SKIPPED instead of FAIL, and only a real FAIL opens Repair. The Key art page reads its cache on a worker thread and rows grow with the text size so nothing is cut, even at Very large.",
    };
    return notes;
}

} // namespace alkuone::whatsnew
