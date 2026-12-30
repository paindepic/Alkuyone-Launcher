#include "gallery.hpp"

#include "fsutil.hpp"
#include "logger.hpp"
#include "paths.hpp"

#include <switch.h>
#include <switch/services/capssc.h>

#include <cstdio>
#include <ctime>

namespace alkuone::gallery {
namespace {

std::string dirPath() {
    static const std::string dir = joinPath(kAppDir, "screenshots");
    return dir;
}

bool isCaptureName(const std::string& name) {
    const std::string low = toLower(name);
    return startsWith(low, "alkuone-") && endsWith(low, ".jpg");
}

// "alkuone-20261230-142530.jpg" -> "2026-12-30 14:25:30" (name when unusual).
std::string dateFromName(const std::string& name) {
    // alkuone-YYYYMMDD-HHMMSS.jpg
    if (name.size() >= 24 && name[8] == '-' && name[17] == '-') {
        const std::string d = name.substr(8, 8);
        const std::string t = name.substr(17, 6);
        bool digits = d.size() == 8 && t.size() == 6;
        for (char c : d) {
            digits = digits && c >= '0' && c <= '9';
        }
        for (char c : t) {
            digits = digits && c >= '0' && c <= '9';
        }
        if (digits) {
            return d.substr(0, 4) + "-" + d.substr(4, 2) + "-" + d.substr(6, 2) + " " + t.substr(0, 2) + ":" +
                   t.substr(2, 2) + ":" + t.substr(4, 2);
        }
    }
    return name;
}

} // namespace

std::vector<Capture> listCaptures() {
    std::vector<Capture> out;
    const std::string dir = dirPath();
    const std::vector<std::string> names = listDir(dir);
    for (auto it = names.rbegin(); it != names.rend(); ++it) {
        if (!isCaptureName(*it)) {
            continue;
        }
        Capture c;
        c.name = *it;
        c.path = joinPath(dir, *it);
        c.date = dateFromName(c.name);
        c.bytes = fileSize(c.path);
        if (c.bytes > 0) {
            out.push_back(std::move(c));
        }
    }
    return out;
}

bool captureScreen(std::string& outName, std::string& error) {
    outName.clear();
    error.clear();
    const std::string dir = dirPath();
    if (!ensureDir(dir)) {
        error = "Cannot create the screenshots folder on the SD card.";
        return false;
    }
    const Result irc = capsscInitialize();
    if (R_FAILED(irc)) {
        char buf[96];
        std::snprintf(buf, sizeof(buf), "Screenshot service unavailable (0x%08X).", static_cast<unsigned>(irc));
        error = buf;
        return false;
    }
    std::vector<unsigned char> buffer(CAPSSC_JPEG_BUFFER_SIZE);
    u64 jpegSize = 0;
    const Result rc =
        capsscCaptureJpegScreenShot(&jpegSize, buffer.data(), buffer.size(), ViLayerStack_Default, 100000000LL);
    capsscExit();
    if (R_FAILED(rc)) {
        char buf[128];
        std::snprintf(buf, sizeof(buf),
                      "The console refused the capture (0x%08X). On old firmware this needs debug mode; the console Capture button still works.",
                      static_cast<unsigned>(rc));
        error = buf;
        return false;
    }
    if (jpegSize < 1024 || jpegSize > buffer.size() || buffer[0] != 0xFF || buffer[1] != 0xD8) {
        error = "The screenshot came back empty.";
        return false;
    }
    char stamp[32];
    const std::time_t now = std::time(nullptr);
    std::tm tm{};
    localtime_r(&now, &tm);
    std::strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", &tm);
    std::string name = std::string("alkuone-") + stamp + ".jpg";
    std::string path = joinPath(dir, name);
    for (int n = 2; fileExists(path) && n < 100; ++n) {
        name = std::string("alkuone-") + stamp + "-" + std::to_string(n) + ".jpg";
        path = joinPath(dir, name);
    }
    std::vector<unsigned char> bytes(buffer.begin(), buffer.begin() + static_cast<std::ptrdiff_t>(jpegSize));
    if (!writeFileBytes(path, bytes)) {
        error = "Cannot write the screenshot to sdmc:/switch/Alkuone/screenshots.";
        return false;
    }
    outName = name;
    addLog(LogSource::LAUNCHER, "Screenshot saved: " + name + " (" + std::to_string(jpegSize) + " B)");
    return true;
}

bool deleteCapture(const Capture& capture) {
    if (!isCaptureName(capture.name)) {
        return false;
    }
    const bool ok = removeFile(joinPath(dirPath(), capture.name));
    if (ok) {
        addLog(LogSource::LAUNCHER, "Screenshot deleted: " + capture.name);
    }
    return ok;
}

} // namespace alkuone::gallery
