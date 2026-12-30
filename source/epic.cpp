#include "epic.hpp"

#include "fsutil.hpp"
#include "http.hpp"
#include "paths.hpp"
#include "version.hpp"

#include <curl/curl.h>

#include <cstdio>
#include <sstream>
#include <thread>
#include <vector>

namespace alkuone {
namespace {

constexpr const char* kBaseProd = "https://account-public-service-prod.ol.epicgames.com";
constexpr const char* kBase03 = "https://account-public-service-prod03.ol.epicgames.com";
constexpr const char* kBasicClient =
    "OThmN2U0MmMyZTNhNGY4NmE3NGViNDNmYmI0MWVkMzk6MGEyNDQ5YTItMDAxYS00NTFlLWFmZWMtM2U4MTI5MDFjNGQ3";
constexpr const char* kBasicFortnite =
    "M2Y2OWU1NmM3NjQ5NDkyYzhjYzI5ZjFhZjA4YThhMTI6YjUxZWU5Y2IxMjIzNGY1MGE2OWVmYTY3ZWY1MzgxMmU";

size_t writeBody(char* ptr, size_t size, size_t nmemb, void* userdata) {
    auto* out = static_cast<std::string*>(userdata);
    size_t total = size * nmemb;
    if (out->size() + total > 65536) {
        return 0; // too large for an auth response
    }
    out->append(ptr, total);
    return total;
}

struct EpicHttp {
    bool transportOk = false;
    long status = 0;
    std::string body;
    std::string err;
};

EpicHttp epicRequest(const std::string& url, bool post, const std::string& postBody,
                     const std::vector<std::string>& headers, long timeoutSec = 15) {
    EpicHttp res;
    CURL* c = curl_easy_init();
    if (!c) {
        res.err = "Network unavailable";
        return res;
    }
    char errBuf[CURL_ERROR_SIZE] = {};
    struct curl_slist* headerList = nullptr;
    curl_easy_setopt(c, CURLOPT_URL, url.c_str());
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 10L);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, timeoutSec);
    curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
    // The Switch has no CA bundle configured for libcurl in this homebrew.
    curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 0L);
    curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, 0L);
    curl_easy_setopt(c, CURLOPT_USERAGENT, "Alkuone/" ALKUONE_VERSION);
    curl_easy_setopt(c, CURLOPT_ERRORBUFFER, errBuf);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, writeBody);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &res.body);
    for (const auto& h : headers) {
        headerList = curl_slist_append(headerList, h.c_str());
    }
    if (headerList != nullptr) {
        curl_easy_setopt(c, CURLOPT_HTTPHEADER, headerList);
    }
    if (post) {
        curl_easy_setopt(c, CURLOPT_POST, 1L);
        curl_easy_setopt(c, CURLOPT_POSTFIELDS, postBody.c_str());
        curl_easy_setopt(c, CURLOPT_POSTFIELDSIZE, static_cast<long>(postBody.size()));
    }
    // GET requests are retried once on a transient failure (curl error, HTTP 5xx).
    for (int attempt = 0; attempt < 2; ++attempt) {
        res = EpicHttp{};
        errBuf[0] = '\0';
        CURLcode rc = curl_easy_perform(c);
        if (rc == CURLE_OK) {
            res.transportOk = true;
            curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &res.status);
        } else {
            res.err = errBuf[0] ? errBuf : curl_easy_strerror(rc);
        }
        const bool transient = rc != CURLE_OK || (res.status >= 500 && res.status <= 599);
        if (attempt == 0 && !post && transient) {
            std::this_thread::sleep_for(std::chrono::milliseconds(250));
            continue;
        }
        break;
    }
    if (headerList != nullptr) {
        curl_slist_free_all(headerList);
    }
    curl_easy_cleanup(c);
    return res;
}

// Minimal extractor for a string field in a flat JSON response (handles \\ and \" escapes).
std::string jsonString(const std::string& body, const std::string& key) {
    const std::string needle = "\"" + key + "\"";
    size_t pos = 0;
    while ((pos = body.find(needle, pos)) != std::string::npos) {
        size_t i = pos + needle.size();
        while (i < body.size() && (body[i] == ' ' || body[i] == '\t' || body[i] == '\r' || body[i] == '\n')) {
            ++i;
        }
        if (i >= body.size() || body[i] != ':') {
            pos += needle.size();
            continue;
        }
        ++i;
        while (i < body.size() && (body[i] == ' ' || body[i] == '\t' || body[i] == '\r' || body[i] == '\n')) {
            ++i;
        }
        if (i >= body.size() || body[i] != '"') {
            pos += needle.size();
            continue;
        }
        ++i;
        std::string out;
        while (i < body.size() && body[i] != '"') {
            if (body[i] == '\\' && i + 1 < body.size()) {
                char esc = body[i + 1];
                if (esc == 'n') {
                    out += '\n';
                } else if (esc == 'r') {
                    out += '\r';
                } else if (esc == 't') {
                    out += '\t';
                } else {
                    out += esc;
                }
                i += 2;
            } else {
                out += body[i];
                ++i;
            }
        }
        return out;
    }
    return "";
}

std::string statusError(const EpicHttp& r) {
    if (!r.transportOk) {
        return shortNetError(r.err);
    }
    if (r.status == 401 || r.status == 403) {
        return "Epic sign-in refused (HTTP " + std::to_string(r.status) + ")";
    }
    if (r.status == 429) {
        return "Epic servers busy, try again later";
    }
    if (r.status >= 500) {
        return "Epic servers unavailable (HTTP " + std::to_string(r.status) + ")";
    }
    return "Epic error (HTTP " + std::to_string(r.status) + ")";
}

std::string getClientCredentials(std::string& error) {
    EpicHttp r = epicRequest(std::string(kBaseProd) + "/account/api/oauth/token", true,
                             "grant_type=client_credentials",
                             { "Content-Type: application/x-www-form-urlencoded",
                               std::string("Authorization: Basic ") + kBasicClient });
    if (!r.transportOk || r.status != 200) {
        error = statusError(r);
        return "";
    }
    std::string token = jsonString(r.body, "access_token");
    if (token.empty()) {
        error = "Epic response has no access_token";
    }
    return token;
}

} // namespace

EpicAuth loadEpicAuth() {
    EpicAuth auth;
    std::string text;
    if (!readFile(kEpicAuthPath, text)) {
        return auth;
    }
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#') {
            continue;
        }
        size_t eq = line.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        std::string key = toLower(trim(line.substr(0, eq)));
        std::string value = trim(line.substr(eq + 1));
        if (key == "account_id") {
            auth.accountId = value;
        } else if (key == "device_id") {
            auth.deviceId = value;
        } else if (key == "secret") {
            auth.secret = value;
        } else if (key == "display_name") {
            auth.displayName = value;
        }
    }
    return auth;
}

bool saveEpicAuth(const EpicAuth& auth) {
    if (!ensureDir(kAppDir)) {
        return false;
    }
    std::string text;
    text += "# Alkuone - Epic Games account (device auth)\n";
    text += "account_id=" + auth.accountId + "\n";
    text += "device_id=" + auth.deviceId + "\n";
    text += "secret=" + auth.secret + "\n";
    text += "display_name=" + auth.displayName + "\n";
    return writeFile(kEpicAuthPath, text);
}

void clearEpicAuth() {
    removeFile(kEpicAuthPath);
}

EpicDeviceCode startEpicDeviceAuth() {
    EpicDeviceCode out;
    std::string err;
    std::string clientToken = getClientCredentials(err);
    if (clientToken.empty()) {
        out.error = err.empty() ? "Epic sign-in failed" : err;
        return out;
    }
    EpicHttp r = epicRequest(std::string(kBase03) + "/account/api/oauth/deviceAuthorization", true, "",
                             { "Content-Type: application/x-www-form-urlencoded",
                               "Authorization: Bearer " + clientToken });
    if (!r.transportOk || r.status != 200) {
        out.error = statusError(r);
        return out;
    }
    out.deviceCode = jsonString(r.body, "device_code");
    out.verificationUri = jsonString(r.body, "verification_uri_complete");
    if (out.verificationUri.empty()) {
        out.verificationUri = jsonString(r.body, "verification_uri");
    }
    if (out.verificationUri.empty()) {
        out.verificationUri = "https://www.epicgames.com/activate";
    }
    out.userCode = jsonString(r.body, "user_code");
    if (out.deviceCode.empty()) {
        out.error = "Epic response has no device_code";
        return out;
    }
    out.ok = true;
    return out;
}

bool pollEpicDeviceAuth(const std::string& deviceCode, EpicAuth& out, bool& pending, std::string& error) {
    pending = false;
    error.clear();
    EpicHttp r = epicRequest(std::string(kBase03) + "/account/api/oauth/token", true,
                             "grant_type=device_code&device_code=" + deviceCode,
                             { "Content-Type: application/x-www-form-urlencoded",
                               std::string("Authorization: Basic ") + kBasicClient });
    if (!r.transportOk) {
        // Tolerate a short network hiccup: let the caller's polling loop retry.
        pending = true;
        return false;
    }
    if (r.status != 200) {
        if (r.body.find("authorization_pending") != std::string::npos ||
            r.body.find("slow_down") != std::string::npos) {
            pending = true;
            return false;
        }
        error = statusError(r);
        return false;
    }

    const std::string dauthToken = jsonString(r.body, "access_token");
    const std::string accountId = jsonString(r.body, "account_id");
    const std::string displayName = jsonString(r.body, "displayName");
    if (dauthToken.empty() || accountId.empty()) {
        error = "incomplete Epic response";
        return false;
    }

    // Exchange the DAuth token for a launcher token (Android client), then create a
    // persistent device auth for this account (same flow as FortniteSwitchLatestLauncher).
    EpicHttp ex = epicRequest(std::string(kBase03) + "/account/api/oauth/exchange", false, "",
                              { "Authorization: Bearer " + dauthToken });
    if (!ex.transportOk || ex.status != 200) {
        error = statusError(ex);
        return false;
    }
    const std::string exchangeCode = jsonString(ex.body, "code");
    if (exchangeCode.empty()) {
        error = "Epic response has no exchange code";
        return false;
    }
    EpicHttp tok = epicRequest(std::string(kBase03) + "/account/api/oauth/token", true,
                               "grant_type=exchange_code&exchange_code=" + exchangeCode,
                               { "Content-Type: application/x-www-form-urlencoded",
                                 std::string("Authorization: Basic ") + kBasicFortnite });
    if (!tok.transportOk || tok.status != 200) {
        error = statusError(tok);
        return false;
    }
    const std::string launcherToken = jsonString(tok.body, "access_token");
    if (launcherToken.empty()) {
        error = "Epic response has no access_token";
        return false;
    }

    EpicHttp da = epicRequest(std::string(kBase03) + "/account/api/public/account/" + accountId + "/deviceAuth", true,
                              "", { "Authorization: Bearer " + launcherToken, "Content-Type: application/json" });
    if (!da.transportOk || da.status != 200) {
        error = statusError(da);
        return false;
    }
    out.accountId = accountId;
    out.deviceId = jsonString(da.body, "deviceId");
    out.secret = jsonString(da.body, "secret");
    out.displayName = displayName.empty() ? "Epic" : displayName;
    if (!out.valid()) {
        error = "Epic response has no device auth";
        return false;
    }
    return true;
}

std::string getEpicExchangeCode(const EpicAuth& auth, std::string& error) {
    error.clear();
    if (!auth.valid()) {
        error = "Epic account not signed in";
        return "";
    }
    EpicHttp r = epicRequest(std::string(kBase03) + "/account/api/oauth/token", true,
                             "grant_type=device_auth&account_id=" + auth.accountId + "&device_id=" + auth.deviceId +
                                 "&secret=" + auth.secret,
                             { "Content-Type: application/x-www-form-urlencoded",
                               std::string("Authorization: Basic ") + kBasicFortnite });
    if (!r.transportOk || r.status != 200) {
        if (r.status == 400 && (r.body.find("18031") != std::string::npos ||
                                r.body.find("invalid_grant") != std::string::npos)) {
            error = "Epic token is invalid. Sign in again on the Epic Games account page.";
        } else {
            error = statusError(r);
        }
        return "";
    }
    const std::string accessToken = jsonString(r.body, "access_token");
    if (accessToken.empty()) {
        error = "Epic response has no access_token";
        return "";
    }
    EpicHttp ex = epicRequest(std::string(kBase03) + "/account/api/oauth/exchange", false, "",
                              { "Authorization: Bearer " + accessToken });
    if (!ex.transportOk || ex.status != 200) {
        error = statusError(ex);
        return "";
    }
    const std::string code = jsonString(ex.body, "code");
    if (code.empty()) {
        error = "Epic response has no exchange code";
    }
    return code;
}

} // namespace alkuone
