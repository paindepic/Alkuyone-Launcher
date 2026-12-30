#include "http.hpp"

#include "version.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <curl/curl.h>
#include <mutex>

namespace alkuone {
namespace {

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

} // namespace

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
        res.error = "curl: init failed";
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

    CURLcode rc = curl_easy_perform(c);
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &res.status);
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
    res.latencyMs = static_cast<int>(ms < 1 ? 1 : ms);
    if (rc == CURLE_OK) {
        if (res.body.size() > maxBytes) {
            res.ok = false;
            res.error = "response too large";
        } else if (res.status < 200 || res.status >= 300) {
            res.ok = false;
            res.error = "HTTP " + std::to_string(res.status);
        } else {
            res.ok = true;
        }
    } else {
        res.error = errBuf[0] ? errBuf : curl_easy_strerror(rc);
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
    CURL* c = curl_easy_init();
    if (!c) {
        res.error = "curl: init failed";
        return res;
    }
    FILE* f = std::fopen(destPath.c_str(), "wb");
    if (!f) {
        curl_easy_cleanup(c);
        res.error = "cannot write " + destPath;
        return res;
    }
    char errBuf[CURL_ERROR_SIZE] = {};
    ProgressCtx pctx;
    pctx.callback = &progress;

    setCommon(c, url);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, writeFile);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, f);
    curl_easy_setopt(c, CURLOPT_ERRORBUFFER, errBuf);
    curl_easy_setopt(c, CURLOPT_LOW_SPEED_LIMIT, 1024L);
    curl_easy_setopt(c, CURLOPT_LOW_SPEED_TIME, 30L);
    if (progress) {
        curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
        curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, xferInfo);
        curl_easy_setopt(c, CURLOPT_XFERINFODATA, &pctx);
    }

    CURLcode rc = curl_easy_perform(c);
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &res.status);
    bool closeOk = std::fclose(f) == 0;
    curl_easy_cleanup(c);

    if (rc == CURLE_OK && closeOk && res.status >= 200 && res.status < 300) {
        res.ok = true;
    } else {
        if (rc != CURLE_OK) {
            res.error = errBuf[0] ? errBuf : curl_easy_strerror(rc);
        } else if (!closeOk) {
            res.error = "write error on the SD card";
        } else {
            res.error = "HTTP " + std::to_string(res.status);
        }
        std::remove(destPath.c_str());
    }
    return res;
}

} // namespace alkuone
