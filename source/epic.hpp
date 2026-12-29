#pragma once

#include <string>

namespace alkuone {

// Persistent Epic Games device auth (created after the one-time device-code login).
struct EpicAuth {
    std::string accountId;
    std::string deviceId;
    std::string secret;
    std::string displayName;

    bool valid() const {
        return !accountId.empty() && !deviceId.empty() && !secret.empty();
    }
};

struct EpicDeviceCode {
    bool ok = false;
    std::string deviceCode;
    std::string verificationUri;
    std::string userCode;
    std::string error;
};

// Device auth stored in sdmc:/switch/Alkuone/epic_auth.txt.
EpicAuth loadEpicAuth();
bool saveEpicAuth(const EpicAuth& auth);
void clearEpicAuth();

// Official Epic servers (FortniteSwitchLatestLauncher 1.0.3 device auth flow):
//  1. ask Epic for a device code the user approves on epicgames.com/activate
//  2. poll until approved, then create a persistent device auth
//  3. at launch, exchange the device auth for a one-time exchange code
EpicDeviceCode startEpicDeviceAuth();

// Poll the token endpoint for the pending device code.
// Returns true when the account is authenticated (out filled). pending stays true
// while the user has not approved the code yet.
bool pollEpicDeviceAuth(const std::string& deviceCode, EpicAuth& out, bool& pending, std::string& error);

// Get a one-time exchange code used in UECommandLine.txt (AUTH_TYPE=exchangecode).
std::string getEpicExchangeCode(const EpicAuth& auth, std::string& error);

} // namespace alkuone
