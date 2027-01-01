#pragma once

#ifndef ALKUONE_VERSION
#define ALKUONE_VERSION "1.3.6"
#endif

// Version of the embedded patch set (romfs). Bump it when romfs patches change.
#define ALKUONE_DATA_VERSION "1"

namespace alkuone {

inline constexpr const char* kAppVersion = ALKUONE_VERSION;
inline constexpr const char* kDataVersion = ALKUONE_DATA_VERSION;

} // namespace alkuone
