#include "http.hpp"

#include "logger.hpp"
#include "version.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <curl/curl.h>
#include <mutex>
#include <thread>

namespace alkuone {
namespace {

std::mutex gNetErrMutex;
std::string gLastNetError;

// Keeps the last failed request for the Diagnostics page and writes it to the
// log with its readable error code.
void noteNetError(const std::string& message, long status = 0) {
    if (message.empty()) {
        return;
    }
    const std::string code = netErrorCode(message, status);
    std::time_t tt = std::time(nullptr);
    std::tm tmBuf{};
    localtime_r(&tt, &tmBuf);
    char stamp[16];
    std::snprintf(stamp, sizeof(stamp), "%02d:%02d:%02d", tmBuf.tm_hour, tmBuf.tm_min, tmBuf.tm_sec);
    {
        std::lock_guard<std::mutex> lock(gNetErrMutex);
        gLastNetError = std::string(stamp) + " · [" + code + "] " + message;
    }
    traceLog("[" + code + "] " + message);
}

size_t writeString(char* ptr, size_t size, size_t nmemb, void* userdata) {
    auto* out = static_cast<std::string*>(userdata);
    size_t total = size * nmemb;
    if (out->size() + total > 1024 * 1024) {
        // Too large: abort.
        return 0;
    }
    out->append(ptr, total);
    return total;
}

size_t writeFile(char* ptr, size_t size, size_t nmemb, void* userdata) {
    FILE* f = static_cast<FILE*>(userdata);
    return std::fwrite(ptr, size, nmemb, f) * size;
}

struct ProgressCtx {
    const std::function<void(double)>* callback = nullptr;
};

int xferInfo(void* p, curl_off_t dltotal, curl_off_t dlnow, curl_off_t, curl_off_t) {
    auto* ctx = static_cast<ProgressCtx*>(p);
    if (ctx && ctx->callback && *ctx->callback && dltotal > 0) {
        double frac = static_cast<double>(dlnow) / static_cast<double>(dltotal);
        if (frac < 0.0) frac = 0.0;
        if (frac > 1.0) frac = 1.0;
        (*ctx->callback)(frac);
    }
    return 0;
}

void setCommon(CURL* c, const std::string& url) {
    curl_easy_setopt(c, CURLOPT_URL, url.c_str());
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_MAXREDIRS, 5L);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 10L);
    curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(c, CURLOPT_USERAGENT, "Alkuone/" ALKUONE_VERSION);
    curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, 2L);
}

std::string lowerCopy(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

} // namespace

std::string shortNetError(const std::string& raw, long status) {
    if (status == 401 || status == 403) {
        return "API key refused";
    }
    if (status == 404) {
        return "Not available on this backend (HTTP 404)";
    }
    if (status == 429) {
        return "Backend busy, try again later (HTTP 429)";
    }
    if (status >= 500 && status <= 599) {
        return "Backend error (HTTP " + std::to_string(status) + ")";
    }
    const std::string low = lowerCopy(raw);
    if (low.empty()) {
        return status > 0 ? ("HTTP " + std::to_string(status)) : std::string("Network unavailable");
    }
    if (low.find("resolve") != std::string::npos) {
        return "Server not found (DNS)";
    }
    if (low.find("timed out") != std::string::npos || low.find("timeout") != std::string::npos) {
        return "Server not responding (timeout)";
    }
    if (low.find("refused") != std::string::npos) {
        return "Connection refused (backend off or wrong port)";
    }
    if (low.find("ssl") != std::string::npos || low.find("certificate") != std::string::npos) {
        return "TLS certificate refused";
    }
    if (low.find("unreachable") != std::string::npos || low.find("network") != std::string::npos ||
        low.find("init failed") != std::string::npos) {
        return "Network unavailable";
    }
    if (status > 0) {
        return "HTTP " + std::to_string(status);
    }
    std::string shortMsg;
    for (char c : raw) {
        if (c != '\r' && c != '\n') {
            shortMsg += c;
        }
        if (shortMsg.size() >= 72) {
            shortMsg += "...";
            break;
        }
    }
    return shortMsg.empty() ? std::string("Request failed") : shortMsg;
}

std::string netErrorCode(const std::string& raw, long status) {
    if (status == 401 || status == 403) {
        return "E-NET-06";
    }
    if (status == 429) {
        return "E-NET-09";
    }
    if (status >= 500 && status <= 599) {
        return "E-NET-05";
    }
    if (status == 404) {
        return "E-NET-10";
    }
    const std::string low = lowerCopy(raw);
    if (low.find("no connection") != std::string::npos || low.find("offline") != std::string::npos ||
        low.find("network unavailable") != std::string::npos) {
        return "E-NET-01";
    }
    if (low.find("dns") != std::string::npos || low.find("resolve") != std::string::npos ||
        low.find("not found") != std::string::npos) {
        return "E-NET-02";
    }
    if (low.find("timeout") != std::string::npos || low.find("timed out") != std::string::npos ||
        low.find("not responding") != std::string::npos) {
        return "E-NET-03";
    }
    if (low.find("refused") != std::string::npos) {
        return "E-NET-04";
    }
    if (low.find("tls") != std::string::npos || low.find("ssl") != std::string::npos ||
        low.find("certificate") != std::string::npos) {
        return "E-NET-07";
    }
    if (status > 0) {
        return "E-NET-11";
    }
    return "E-NET-08";
}

bool httpInit() {
    return curl_global_init(CURL_GLOBAL_DEFAULT) == CURLE_OK;
}

void httpExit() {
    curl_global_cleanup();
}

HttpResponse httpRequest(const std::string& method, const std::string& url,
                         const std::vector<std::string>& headers, const std::string& body,
                         size_t maxBytes, long timeoutSeconds, bool allowSelfSigned) {
    HttpResponse res;
    CURL* c = curl_easy_init();
    if (!c) {
        res.error = "Network unavailable";
        return res;
    }
    char errBuf[CURL_ERROR_SIZE] = {};
    const auto t0 = std::chrono::steady_clock::now();
    const long timeoutMs = std::max(1000L, timeoutSeconds * 1000L);
    curl_easy_setopt(c, CURLOPT_URL, url.c_str());
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_MAXREDIRS, 3L);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT_MS, std::min(timeoutMs, 3000L));
    curl_easy_setopt(c, CURLOPT_TIMEOUT_MS, timeoutMs);
    curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(c, CURLOPT_USERAGENT, "Alkuone/" ALKUONE_VERSION);
    curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, allowSelfSigned ? 0L : 1L);
    curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, allowSelfSigned ? 0L : 2L);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, writeString);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &res.body);
    curl_easy_setopt(c, CURLOPT_ERRORBUFFER, errBuf);

    curl_slist* headerList = nullptr;
    for (const auto& h : headers) {
        headerList = curl_slist_append(headerList, h.c_str());
    }
    if (headerList != nullptr) {
        curl_easy_setopt(c, CURLOPT_HTTPHEADER, headerList);
    }
    if (!body.empty() || method == "POST" || method == "PUT" || method == "PATCH") {
        curl_easy_setopt(c, CURLOPT_POSTFIELDS, body.data());
        curl_easy_setopt(c, CURLOPT_POSTFIELDSIZE, static_cast<long>(body.size()));
    }
    if (method != "GET" && method != "POST") {
        curl_easy_setopt(c, CURLOPT_CUSTOMREQUEST, method.c_str());
    } else if (method == "POST") {
        curl_easy_setopt(c, CURLOPT_POST, 1L);
    }

    // GET requests are retried once on a transient failure (curl error, timeout,
    // HTTP 5xx). POST and other methods are never replayed automatically.
    CURLcode rc = CURLE_OK;
    for (int attempt = 0; attempt < 2; ++attempt) {
        errBuf[0] = '\0';
        res.status = 0;
        res.body.clear();
        res.error.clear();
        rc = curl_easy_perform(c);
        curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &res.status);
        const bool transient = rc != CURLE_OK || (res.status >= 500 && res.status <= 599);
        if (attempt == 0 && method == "GET" && transient) {
            std::this_thread::sleep_for(std::chrono::milliseconds(250));
            continue;
        }
        break;
    }
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
    res.latencyMs = static_cast<int>(ms < 1 ? 1 : ms);
    if (rc == CURLE_OK) {
        if (res.body.size() > maxBytes) {
            res.ok = false;
            res.error = "Response too large";
            noteNetError(res.error, res.status);
        } else if (res.status < 200 || res.status >= 300) {
            res.ok = false;
            res.error = shortNetError("", res.status);
            noteNetError(res.error, res.status);
        } else {
            res.ok = true;
        }
    } else {
        res.error = shortNetError(errBuf[0] ? errBuf : curl_easy_strerror(rc), res.status);
        noteNetError(res.error, res.status);
    }
    if (headerList != nullptr) {
        curl_slist_free_all(headerList);
    }
    curl_easy_cleanup(c);
    return res;
}

HttpResponse httpGet(const std::string& url, size_t maxBytes, long timeoutSeconds) {
    return httpRequest("GET", url, {}, {}, maxBytes, timeoutSeconds, false);
}

DownloadResult httpDownload(const std::string& url, const std::string& destPath,
                            const std::function<void(double)>& progress) {
    DownloadResult res;
    // One automatic retry on a transient failure (curl error, timeout, HTTP 5xx).
    for (int attempt = 0; attempt < 2; ++attempt) {
        res = DownloadResult{};
        CURL* c = curl_easy_init();
        if (!c) {
            res.error = "Network unavailable";
            return res;
        }
        FILE* f = std::fopen(destPath.c_str(), "wb");
        if (!f) {
            curl_easy_cleanup(c);
            res.error = "Cannot write on the SD card";
            return res;
        }
        char errBuf[CURL_ERROR_SIZE] = {};
        ProgressCtx pctx;
        pctx.callback = &progress;

        setCommon(c, url);
        curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, writeFile);
        curl_easy_setopt(c, CURLOPT_WRITEDATA, f);
        curl_easy_setopt(c, CURLOPT_ERRORBUFFER, errBuf);
        curl_easy_setopt(c, CURLOPT_TIMEOUT, 300L);
        curl_easy_setopt(c, CURLOPT_LOW_SPEED_LIMIT, 1024L);
        curl_easy_setopt(c, CURLOPT_LOW_SPEED_TIME, 30L);
        if (progress) {
            curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
            curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, xferInfo);
            curl_easy_setopt(c, CURLOPT_XFERINFODATA, &pctx);
        }

        CURLcode rc = curl_easy_perform(c);
        curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &res.status);
        const bool closeOk = std::fclose(f) == 0;
        curl_easy_cleanup(c);

        if (rc == CURLE_OK && closeOk && res.status >= 200 && res.status < 300) {
            res.ok = true;
            return res;
        }
        if (rc != CURLE_OK) {
            res.error = shortNetError(errBuf[0] ? errBuf : curl_easy_strerror(rc), res.status);
        } else if (!closeOk) {
            res.error = "Write error on the SD card";
        } else {
            res.error = shortNetError("", res.status);
        }
        std::remove(destPath.c_str());
        const bool transient = rc != CURLE_OK || (res.status >= 500 && res.status <= 599);
        if (attempt == 0 && transient) {
            res.error.clear();
            std::this_thread::sleep_for(std::chrono::milliseconds(250));
            continue;
        }
        break;
    }
    noteNetError(res.error, res.status);
    return res;
}

std::string lastNetError() {
    std::lock_guard<std::mutex> lock(gNetErrMutex);
    return gLastNetError;
}

} // namespace alkuone
