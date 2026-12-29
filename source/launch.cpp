#include "launch.hpp"

#include "paths.hpp"

#include <switch.h>

namespace alkuone {

Result launchFortnite() {
    return appletRequestLaunchApplication(kFortniteTitleId, nullptr);
}

bool prepareNextLoad(const std::string& nroPath) {
    if (!envHasNextLoad()) {
        return false;
    }
    return R_SUCCEEDED(envSetNextLoad(nroPath.c_str(), nroPath.c_str()));
}

} // namespace alkuone
