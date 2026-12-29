#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace alkuone {

// SHA-256 of a memory buffer, lowercase hex.
std::string sha256Hex(const void* data, size_t len);

// SHA-256 of a file, lowercase hex. Returns false when the file cannot be read.
bool sha256File(const std::string& path, std::string& outHex);

} // namespace alkuone
