#pragma once

// Local player profiles: several local accounts saved on the SD card
// (sdmc:/switch/Alkuone/profiles.json). Each profile stores the account name
// sent to the backend (AUTH_LOGIN), a salted SHA-256 fingerprint of its
// password (never the plain text: no SD file holds the password), the avatar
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
    std::string passwordHash; // salted SHA-256 hex; empty = default password (none)
    std::string passwordSalt; // random hex salt for passwordHash
    std::string avatar = "og01.png";
    long long created = 0;
    long long lastPlayed = 0;
    int launches = 0;

    bool hasPassword() const { return !passwordHash.empty(); }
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

// Password fingerprint helpers. The plain password never reaches the SD card:
// only the salted SHA-256 and the salt are saved. An empty password clears the
// fingerprint (default account password).
std::string profilePasswordHash(const std::string& password, const std::string& salt);
std::string newPasswordSalt();
void setProfilePassword(PlayerProfile& profile, const std::string& password);
void clearProfilePassword(PlayerProfile& profile);
// One-shot migration: a plain password read from an older profiles.json or
// config.ini, kept in RAM only so the current session can use it.
bool takeLegacyProfilePassword(const std::string& id, std::string& out);

} // namespace alkuone
