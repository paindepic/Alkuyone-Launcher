#pragma once

// Local player profiles: several local accounts saved on the SD card
// (sdmc:/switch/Alkuone/profiles.json). Each profile stores the account name
// sent to the backend (AUTH_LOGIN), its password (AUTH_PASSWORD), the avatar
// and basic local stats (games launched, last played, created date). The
// active profile is copied into the configuration at startup and whenever it
// is switched, so the backend uses it at launch.

#include <string>
#include <vector>

namespace alkuone {

struct PlayerProfile {
    std::string id;       // stable id: "p1", "p2", ...
    std::string name;     // display name
    std::string username; // AUTH_LOGIN sent to the local backend
    std::string password; // AUTH_PASSWORD
    std::string avatar = "og01.png";
    long long created = 0;
    long long lastPlayed = 0;
    int launches = 0;
};

struct ProfilesStore {
    std::string activeId;
    std::vector<PlayerProfile> profiles;
};

// sdmc:/switch/Alkuone/profiles.json
const char* profilesPath();
// Load the saved profiles. An empty store when the file is missing or invalid.
ProfilesStore loadProfiles();
bool saveProfiles(const ProfilesStore& store);

PlayerProfile* activeProfile(ProfilesStore& store);
const PlayerProfile* findProfile(const ProfilesStore& store, const std::string& id);
const PlayerProfile* findProfileByUsername(const ProfilesStore& store, const std::string& username);
// Next free id ("p<max+1>").
std::string newProfileId(const ProfilesStore& store);

} // namespace alkuone
