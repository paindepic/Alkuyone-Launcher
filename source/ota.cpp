#include "ota.hpp"

#include "fsutil.hpp"
#include "http.hpp"
#include "json.hpp"
#include "sha256.hpp"
#include "version.hpp"

#include <cstdio>
#include <cstdlib>
#include <vector>

namespace alkuone {
namespace {

std::string stripV(std::string s) {
    s = trim(s);
    if (!s.empty() && (s[0] == 'v' || s[0] == 'V')) {
        s.erase(0, 1);
    }
    return s;
}

std::string tagVersion(const std::string& tag) {
    // Accept "v0.5.1", "0.5.1" and prefixed tags such as "release-v0.5.1".
    const std::string t = trim(tag);
    const size_t vPos = t.find_last_of("vV");
    if (vPos != std::string::npos && vPos + 1 < t.size() && t[vPos + 1] >= '0' && t[vPos + 1] <= '9') {
        if (vPos == 0 || !(t[vPos - 1] >= '0' && t[vPos - 1] <= '9')) {
            return t.substr(vPos + 1);
        }
    }
    return stripV(t);
}

bool isHex64(const std::string& s) {
    if (s.size() != 64) {
        return false;
    }
    for (char c : s) {
        const bool ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
        if (!ok) {
            return false;
        }
    }
    return true;
}

} // namespace

int compareVersions(const std::string& a, const std::string& b) {
    auto parts = [](const std::string& v) {
        std::vector<long> out;
        const std::string s = stripV(v);
        size_t pos = 0;
        while (pos <= s.size()) {
            const size_t dot = s.find('.', pos);
            const std::string part = s.substr(pos, dot == std::string::npos ? std::string::npos : dot - pos);
            out.push_back(std::strtol(part.c_str(), nullptr, 10));
            if (dot == std::string::npos) {
                break;
            }
            pos = dot + 1;
        }
        return out;
    };
    const std::vector<long> pa = parts(a);
    const std::vector<long> pb = parts(b);
    const size_t n = pa.size() > pb.size() ? pa.size() : pb.size();
    for (size_t i = 0; i < n; ++i) {
        const long va = i < pa.size() ? pa[i] : 0;
        const long vb = i < pb.size() ? pb[i] : 0;
        if (va != vb) {
            return va < vb ? -1 : 1;
        }
    }
    return 0;
}

const std::string& currentVersion() {
    static const std::string v = ALKUONE_VERSION;
    return v;
}

OtaCheck otaCheck(const Config& cfg) {
    OtaCheck out;
    const std::string repo = trim(cfg.otaRepo);
    if (repo.empty() || !isValidOtaRepo(repo)) {
        out.configured = false;
        return out;
    }
    out.configured = true;

    // One request lists the published releases; drafts are skipped and the
    // highest version wins (a prerelease newer than the current build is still
    // offered, which is what beta testers expect).
    const std::string url = "https://api.github.com/repos/" + repo + "/releases?per_page=20";
    const HttpResponse res = httpRequest("GET", url, { "Accept: application/vnd.github+json" }, {}, 512 * 1024, 15);
    if (!res.ok) {
        if (res.status == 403 || res.status == 429) {
            out.error = "GitHub rate limit reached, try again later";
        } else if (res.status == 404) {
            out.error = "Repository or releases not found";
        } else {
            out.error = res.error.empty() ? ("HTTP " + std::to_string(res.status)) : res.error;
        }
        return out;
    }
    Json list;
    std::string parseErr;
    if (!Json::parse(res.body, list, &parseErr) || !list.isArray()) {
        out.error = "Invalid release list from GitHub";
        return out;
    }

    bool found = false;
    Json best;
    std::string bestVersion;
    for (const auto& rel : list.items()) {
        if (!rel.isObject() || rel["draft"].boolean(false)) {
            continue;
        }
        const std::string ver = tagVersion(rel["tag_name"].str());
        if (ver.empty()) {
            continue;
        }
        if (!found || compareVersions(ver, bestVersion) > 0) {
            found = true;
            best = rel;
            bestVersion = ver;
        }
    }
    if (!found) {
        out.error = "No release published yet";
        return out;
    }

    out.reachable = true;
    out.remoteVersion = bestVersion;
    out.notes = best["body"].str();
    out.newer = compareVersions(bestVersion, currentVersion()) > 0;

    // Pick the Alkuone.nro asset (fallback: first .nro asset).
    const Json& assets = best["assets"];
    const Json* chosen = nullptr;
    if (assets.isArray()) {
        for (const auto& asset : assets.items()) {
            const std::string name = asset["name"].str();
            if (name == "Alkuone.nro") {
                chosen = &asset;
                break;
            }
            if (chosen == nullptr && endsWith(toLower(name), ".nro")) {
                chosen = &asset;
            }
        }
    }
    if (chosen != nullptr) {
        out.downloadUrl = (*chosen)["browser_download_url"].str();
        out.size = static_cast<long long>((*chosen)["size"].number(0.0));
        std::string digest = (*chosen)["digest"].str();
        const std::string prefix = "sha256:";
        if (digest.rfind(prefix, 0) == 0) {
            digest = digest.substr(prefix.size());
        }
        digest = toLower(trim(digest));
        if (isHex64(digest)) {
            out.sha256 = digest;
        }
    }
    return out;
}

bool otaInstall(const std::string& downloadUrl, const std::string& expectedSha, long long expectedSize,
                const std::string& selfPath, std::string& error,
                const std::function<void(double)>& progress) {
    if (downloadUrl.empty()) {
        error = "No download link in the release. The update was not installed.";
        return false;
    }
    if (!isHex64(expectedSha)) {
        error = "No SHA-256 published for this release. The update was not installed.";
        return false;
    }
    if (expectedSize <= 0) {
        error = "No file size published for this release. The update was not installed.";
        return false;
    }
    if (selfPath.empty()) {
        error = "NRO path unknown. The update was not installed.";
        return false;
    }

    // Download next to the running NRO so the final rename stays on one volume.
    const std::string partPath = selfPath + ".part";
    const std::string backupPath = selfPath + ".bak";
    removeFile(partPath);

    const DownloadResult dl = httpDownload(downloadUrl, partPath, progress);
    if (!dl.ok) {
        error = dl.error.empty() ? std::string("Download failed. The update was not installed.") : dl.error;
        return false;
    }

    // 1. Exact size.
    const long long actualSize = fileSize(partPath);
    if (actualSize != expectedSize) {
        removeFile(partPath);
        error = "Size mismatch: downloaded " + std::to_string(actualSize) + " bytes, expected " +
                std::to_string(expectedSize) + ". The update was not installed.";
        return false;
    }

    // 2. NRO header (magic "NRO0", at offset 0x10 or 0x00).
    std::vector<unsigned char> header;
    if (!readFileBytes(partPath, header, 0x40) || header.size() < 0x40) {
        removeFile(partPath);
        error = "Downloaded file is too small. The update was not installed.";
        return false;
    }
    const bool magicOk =
        (header[0x10] == 'N' && header[0x11] == 'R' && header[0x12] == 'O' && header[0x13] == '0') ||
        (header[0] == 'N' && header[1] == 'R' && header[2] == 'O' && header[3] == '0');
    if (!magicOk) {
        removeFile(partPath);
        error = "Downloaded file is not an NRO. The update was not installed.";
        return false;
    }

    // 3. SHA-256.
    std::string actualSha;
    if (!sha256File(partPath, actualSha)) {
        removeFile(partPath);
        error = "Cannot read the downloaded file for the SHA-256 check. The update was not installed.";
        return false;
    }
    if (toLower(actualSha) != toLower(expectedSha)) {
        removeFile(partPath);
        error = "SHA-256 mismatch: the download is corrupted or not the official file. The update was not installed.";
        return false;
    }

    // 4. Atomic swap: old NRO -> .bak, verified .part -> NRO; restore on error.
    removeFile(backupPath);
    const bool hadOld = fileExists(selfPath);
    if (hadOld && std::rename(selfPath.c_str(), backupPath.c_str()) != 0) {
        removeFile(partPath);
        error = "Cannot back up the current NRO. The update was not installed.";
        return false;
    }
    if (std::rename(partPath.c_str(), selfPath.c_str()) != 0) {
        if (hadOld) {
            std::rename(backupPath.c_str(), selfPath.c_str());
        }
        removeFile(partPath);
        error = "Cannot replace the NRO on the SD card. The update was not installed.";
        return false;
    }
    return true;
}

} // namespace alkuone
