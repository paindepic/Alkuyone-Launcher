#pragma once

#include <string>
#include <vector>

namespace alkuone {

// Recursive mkdir for sdmc:/... paths.
bool ensureDir(const std::string& path);

bool fileExists(const std::string& path);
// Size in bytes of a regular file, -1 when missing or unreadable.
long long fileSize(const std::string& path);
bool dirExists(const std::string& path);
bool readFile(const std::string& path, std::string& out);
bool readFileBytes(const std::string& path, std::vector<unsigned char>& out, size_t maxBytes = 0);
bool writeFile(const std::string& path, const std::string& data);
bool writeFileBytes(const std::string& path, const std::vector<unsigned char>& data);
bool copyFile(const std::string& src, const std::string& dst);
bool removeFile(const std::string& path);
bool removeDirRecursive(const std::string& path);

// Names (no path) of the entries of a directory, sorted. Empty on error.
std::vector<std::string> listDir(const std::string& path);

std::string joinPath(const std::string& dir, const std::string& name);
std::string parentDir(const std::string& path);
std::string baseName(const std::string& path);
bool endsWith(const std::string& s, const std::string& suffix);
bool startsWith(const std::string& s, const std::string& prefix);
std::string trim(const std::string& s);
std::string toLower(std::string s);

} // namespace alkuone
