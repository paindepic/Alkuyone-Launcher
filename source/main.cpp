#include "fsutil.hpp"
#include "http.hpp"
#include "logger.hpp"
#include "paths.hpp"
#include "perf.hpp"
#include "screen.hpp"
#include "version.hpp"

#include <aurore.hpp>
#include <aurore/cadran.hpp>

#include <cstdlib>
#include <string>

namespace {

std::string resolveSelfPath(int argc, char** argv) {
    if (argc > 0 && argv[0] != nullptr) {
        std::string p = argv[0];
        if (p.rfind("sdmc:/", 0) == 0) {
            if (alkuone::endsWith(p, ".nro")) {
                return p;
            }
        } else if (!p.empty() && p[0] == '/') {
            p = "sdmc:" + p;
            if (alkuone::endsWith(p, ".nro")) {
                return p;
            }
        }
    }
    return alkuone::kSelfPathDefault;
}

} // namespace

int main(int argc, char** argv) {
    alkuone::traceStartupBegin();
    alkuone::perf::start();
    alkuone::addLog(alkuone::LogSource::LAUNCHER,
                    std::string("===== Alkuone ") + alkuone::kAppVersion + " starting =====");
    const char* argv0 = (argc > 0 && argv[0] != nullptr) ? argv[0] : "(none)";
    alkuone::addLog(alkuone::LogSource::LAUNCHER,
                    std::string("argc=") + std::to_string(argc) + " argv[0]=" + argv0);
    try {
        alkuone::addLog(alkuone::LogSource::LAUNCHER, "Step: Aurore init");
        if (!aurore::Application::init()) {
            alkuone::addLog(alkuone::LogSource::LAUNCHER, "ERROR: Aurore init failed");
            return EXIT_FAILURE;
        }
        alkuone::addLog(alkuone::LogSource::LAUNCHER, "Aurore initialized");
        aurore::Application::createWindow("Alkuone");
        alkuone::addLog(alkuone::LogSource::LAUNCHER, "Window created");
        // + opens Alkuone's quick menu (with Restart and Quit) instead of
        // Aurore's global exit action.
        aurore::Application::setGlobalQuit(false);

        // Aurore's Switch wrapper already starts romfs, nifm, sockets and the system services.
        alkuone::httpInit();
        alkuone::addLog(alkuone::LogSource::LAUNCHER, "Network (http) initialized");

        std::string selfPath = resolveSelfPath(argc, argv);
        alkuone::addLog(alkuone::LogSource::LAUNCHER, "Self path: " + selfPath);
        alkuone::addLog(alkuone::LogSource::LAUNCHER, "Step: creating UI activity");
        alkuone::traceStartup("main.beforeActivity");
        aurore::Application::pushActivity(new alkuone::AlkuoneActivity(selfPath));
        alkuone::traceStartup("main.activityPushed");
        alkuone::addLog(alkuone::LogSource::LAUNCHER, "UI activity pushed");
        alkuone::addLog(alkuone::LogSource::LAUNCHER, "Step: entering main loop");
        alkuone::traceStartup("main.beforeLoop");

        bool firstFrame = true;
        for (;;) {
            // A failure inside one frame must never close the launcher on its
            // own: log it and keep the main loop running.
            bool running = false;
            try {
                running = aurore::Application::mainLoop();
            } catch (const std::exception& e) {
                alkuone::addLog(alkuone::LogSource::LAUNCHER, std::string("Main loop error (ignored): ") + e.what());
                continue;
            } catch (...) {
                alkuone::addLog(alkuone::LogSource::LAUNCHER, "Main loop error (ignored)");
                continue;
            }
            if (!running) {
                break;
            }
            if (firstFrame) {
                firstFrame = false;
                alkuone::traceStartup("main.firstFrame");
                alkuone::addLog(alkuone::LogSource::LAUNCHER, "First frame done");
                alkuone::perf::noteFirstFrame();
                alkuone::traceStartupEnd();
            }
        }
        alkuone::traceStartupEnd();
        alkuone::addLog(alkuone::LogSource::LAUNCHER, "Main loop ended, closing normally");
        alkuone::httpExit();
    } catch (const std::exception& e) {
        alkuone::addLog(alkuone::LogSource::LAUNCHER, std::string("Exception: ") + e.what());
        return EXIT_FAILURE;
    } catch (...) {
        alkuone::addLog(alkuone::LogSource::LAUNCHER, "Unknown exception");
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
