#pragma once

#include <functional>
#include <string>

namespace alkuone {

struct HttpResponse {
    bool ok = false;
    long status = 0;
    std::string body;
    std::string error;
};

struct DownloadResult {
    bool ok = false;
    long status = 0;
    std::string error;
};

bool httpInit();
void httpExit();

// GET a small text resource into memory.
HttpResponse httpGet(const std::string& url, size_t maxBytes = 512 * 1024, long timeoutSeconds = 20);

// Download a URL to a file. progress is called with 0.0..1.0 (may be called many times).
DownloadResult httpDownload(const std::string& url, const std::string& destPath,
                            const std::function<void(double)>& progress = nullptr);

} // namespace alkuone
