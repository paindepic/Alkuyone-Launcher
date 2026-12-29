#pragma once

#include <string>
#include <switch.h>

namespace alkuone {

// Launch Fortnite (title 010025400AECE000) through the applet launcher.
Result launchFortnite();

// Ask hbloader to start another NRO when this process returns (used by OTA).
bool prepareNextLoad(const std::string& nroPath);

} // namespace alkuone
