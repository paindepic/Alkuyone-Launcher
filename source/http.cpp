#include "http.hpp"

#include "version.hpp"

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

HttpResponse httpGet(const std::string& url, size_t maxBytes, long timeoutSeconds) {
    HttpResponse res;
    CURL* c = curl_easy_init();
    if (!c) {
        res.error = "curl: initialisation impossible";
        return res;
    }
    char errBuf[CURL_ERROR_SIZE] = {};
    std::string body;
    setCommon(c, url);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, writeString);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &body);
    curl_easy_setopt(c, CURLOPT_ERRORBUFFER, errBuf);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, timeoutSeconds);

    CURLcode rc = curl_easy_perform(c);
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &res.status);
    if (rc == CURLE_OK) {
        res.ok = res.status >= 200 && res.status < 300;
        if (!res.ok) {
            res.error = "HTTP " + std::to_string(res.status);
        } else if (body.size() > maxBytes) {
            res.ok = false;
            res.error = "reponse trop grande";
        } else {
            res.body = body;
        }
    } else {
        res.error = errBuf[0] ? errBuf : curl_easy_strerror(rc);
    }
    curl_easy_cleanup(c);
    return res;
}

DownloadResult httpDownload(const std::string& url, const std::string& destPath,
                            const std::function<void(double)>& progress) {
    DownloadResult res;
    CURL* c = curl_easy_init();
    if (!c) {
        res.error = "curl: initialisation impossible";
        return res;
    }
    FILE* f = std::fopen(destPath.c_str(), "wb");
    if (!f) {
        curl_easy_cleanup(c);
        res.error = "impossible d'ecrire " + destPath;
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
            res.error = "erreur d'ecriture sur la carte SD";
        } else {
            res.error = "HTTP " + std::to_string(res.status);
        }
        std::remove(destPath.c_str());
    }
    return res;
}

} // namespace alkuone
