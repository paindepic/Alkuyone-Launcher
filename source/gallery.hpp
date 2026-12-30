#pragma once

// Screenshot gallery (v1.1.0): captures the current console screen through the
// caps:sc screenshot service and saves it as a JPEG in
// sdmc:/switch/Alkuone/screenshots. Captures are listed newest first, shown
// in the gallery page and deleted from there with confirmation.

#include <string>
#include <vector>

namespace alkuone::gallery {

struct Capture {
    std::string name;  // file name, e.g. alkuone-20261230-142530.jpg
    std::string path;  // full SD path
    std::string date;  // readable date, e.g. 2026-12-30 14:25:30
    long long bytes = 0;
};

// Saved captures in sdmc:/switch/Alkuone/screenshots, newest first. Empty when
// the folder is missing or empty.
std::vector<Capture> listCaptures();

// Take a screenshot of the current screen and save it on the SD card.
// Returns false with a readable error when the console refuses the capture.
bool captureScreen(std::string& outName, std::string& error);

// Delete one saved capture from the SD card.
bool deleteCapture(const Capture& capture);

} // namespace alkuone::gallery
