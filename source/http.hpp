#pragma once

#include <functional>
#include <string>
#include <vector>

namespace alkuone {

struct HttpResponse {
    bool ok = false;
    long status = 0;
    std::string body;
    std::string error;
    int latencyMs = 0;
};

struct DownloadResult {
    bool ok = false;
    long status = 0;
    std::string error;
};

bool httpInit();
void httpExit();

// Short, plain-English reason for a failed request: DNS, timeout, refused
// port, refused API key, backend error. Used for every network error shown
// in the launcher so the user always gets one clear sentence.
std::string shortNetError(const std::string& raw, long status = 0);

// Readable error code for a failed request (E-NET-01 ... E-NET-11), written in
// the log and shown on Diagnostics with the short error. Table in README.md.
std::string netErrorCode(const std::string& raw, long status = 0);

// Last failed request ("HH:MM:SS · reason"), empty when no request failed yet.
// Shown on the Diagnostics page.
std::string lastNetError();

// Generic HTTP request with optional headers and body. Body is returned even
// for non-2xx responses (up to maxBytes) so callers can read API error details.
// timeoutSeconds bounds the whole request; the connect timeout is shorter.
HttpResponse httpRequest(const std::string& method, const std::string& url,
                         const std::vector<std::string>& headers = {}, const std::string& body = "",
                         size_t maxBytes = 512 * 1024, long timeoutSeconds = 8,
                         bool allowSelfSigned = false);

// GET a small text resource into memory.
HttpResponse httpGet(const std::string& url, size_t maxBytes = 512 * 1024, long timeoutSeconds = 20);

// Download a URL to a file. progress is called with 0.0..1.0 (may be called many times).
DownloadResult httpDownload(const std::string& url, const std::string& destPath,
                            const std::function<void(double)>& progress = nullptr);

} // namespace alkuone
