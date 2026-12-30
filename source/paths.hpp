#pragma once

#include <cstdint>

namespace alkuone {

inline constexpr const char* kAppDir = "sdmc:/switch/Alkuone";
inline constexpr const char* kConfigPath = "sdmc:/switch/Alkuone/config.ini";
inline constexpr const char* kEpicAuthPath = "sdmc:/switch/Alkuone/epic_auth.txt";
inline constexpr const char* kDataDir = "sdmc:/switch/Alkuone/data";
inline constexpr const char* kImageCacheDir = "sdmc:/switch/Alkuone/data/images";
inline constexpr const char* kSelfPathDefault = "sdmc:/switch/Alkuone/Alkuone.nro";
inline constexpr const char* kBackupSuffix = ".bak";

inline constexpr const char* kRomfsRoot = "romfs:";
inline constexpr const char* kRomfsFortniteDir = "romfs:/fortnite_ips";
inline constexpr const char* kRomfsVersionsPath = "romfs:/patches_versions.txt";
inline constexpr const char* kRomfsCaDir = "romfs:/exefs/disable_ca_verification";
inline constexpr const char* kRomfsNifmDir = "romfs:/exefs/nfim_ctest";

inline constexpr uint64_t kFortniteTitleId = 0x010025400AECE000ULL;

inline constexpr const char* kUeCommandLinePath =
    "sdmc:/atmosphere/contents/010025400AECE000/romfs/UECommandLine.txt";
inline constexpr const char* kUeCommandLineDir =
    "sdmc:/atmosphere/contents/010025400AECE000/romfs";
inline constexpr const char* kCmdLineBackupPath = "sdmc:/switch/Alkuone/UECommandLine.orig";
inline constexpr const char* kDefaultCommandLine =
    "../../../FortniteGame/FortniteGame.uproject -skippatchcheck";

inline constexpr const char* kHostsDir = "sdmc:/atmosphere/hosts";
inline constexpr const char* kHostsDefaultPath = "sdmc:/atmosphere/hosts/default.txt";

inline constexpr const char* kFortnitePatchDir =
    "sdmc:/atmosphere/exefs_patches/alkuone_fortnite";
inline constexpr const char* kCaPatchDir =
    "sdmc:/atmosphere/exefs_patches/alkuone_disable_ca_verification";
inline constexpr const char* kNifmPatchDir =
    "sdmc:/atmosphere/exefs_patches/alkuone_nfim_ctest";

} // namespace alkuone
