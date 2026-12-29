#include "fsutil.hpp"
#include "http.hpp"
#include "logger.hpp"
#include "paths.hpp"
#include "screen.hpp"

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
    alkuone::addLog(alkuone::LogSource::LAUNCHER, "Demarrage d'Alkuone");
    try {
        if (!aurore::Application::init()) {
            alkuone::addLog(alkuone::LogSource::LAUNCHER, "Echec init Aurore");
            return EXIT_FAILURE;
        }
        alkuone::addLog(alkuone::LogSource::LAUNCHER, "Aurore initialise");
        aurore::Application::createWindow("Alkuone");
        alkuone::addLog(alkuone::LogSource::LAUNCHER, "Fenetre creee");
        aurore::Application::setGlobalQuit(true);

        // Aurore's Switch wrapper already starts romfs, nifm, sockets and the system services.
        alkuone::httpInit();
        alkuone::addLog(alkuone::LogSource::LAUNCHER, "Reseau initialise");

        std::string selfPath = resolveSelfPath(argc, argv);
        alkuone::addLog(alkuone::LogSource::LAUNCHER, "Creation de l'interface");
        aurore::Application::pushActivity(new alkuone::AlkuoneActivity(selfPath));
        alkuone::addLog(alkuone::LogSource::LAUNCHER, "Interface prete");

        while (aurore::Application::mainLoop()) {
        }
        alkuone::addLog(alkuone::LogSource::LAUNCHER, "Fermeture normale");
        alkuone::httpExit();
    } catch (const std::exception& e) {
        alkuone::addLog(alkuone::LogSource::LAUNCHER, std::string("Exception: ") + e.what());
        return EXIT_FAILURE;
    } catch (...) {
        alkuone::addLog(alkuone::LogSource::LAUNCHER, "Exception inconnue");
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
