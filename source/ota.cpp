#include "ota.hpp"

#include "fsutil.hpp"
#include "http.hpp"
#include "paths.hpp"
#include "sha256.hpp"
#include "version.hpp"

#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <vector>

namespace alkuone {
namespace {

bool isHex64(const std::string& s) {
    if (s.size() != 64) {
        return false;
    }
    for (char c : s) {
        bool ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
        if (!ok) {
            return false;
        }
    }
    return true;
}

std::string stripV(std::string s) {
    s = trim(s);
    if (!s.empty() && (s[0] == 'v' || s[0] == 'V')) {
        s.erase(0, 1);
    }
    return s;
}

std::vector<long> versionParts(const std::string& v) {
    std::vector<long> parts;
    std::string s = stripV(v);
    size_t pos = 0;
    while (pos <= s.size()) {
        size_t dot = s.find('.', pos);
        std::string part = s.substr(pos, dot == std::string::npos ? std::string::npos : dot - pos);
        parts.push_back(std::strtol(part.c_str(), nullptr, 10));
        if (dot == std::string::npos) {
            break;
        }
        pos = dot + 1;
    }
    return parts;
}

} // namespace

int compareVersions(const std::string& a, const std::string& b) {
    std::vector<long> pa = versionParts(a);
    std::vector<long> pb = versionParts(b);
    size_t n = pa.size() > pb.size() ? pa.size() : pb.size();
    for (size_t i = 0; i < n; ++i) {
        long va = i < pa.size() ? pa[i] : 0;
        long vb = i < pb.size() ? pb[i] : 0;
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
    if (!isValidOtaRepo(cfg.otaRepo) || trim(cfg.otaRepo).empty()) {
        out.configured = false;
        return out;
    }
    out.configured = true;
    std::string repo = trim(cfg.otaRepo);
    std::string url = "https://raw.githubusercontent.com/" + repo + "/main/version";
    HttpResponse res = httpGet(url, 4096, 15);
    if (!res.ok) {
        out.error = res.error;
        return out;
    }
    std::istringstream in(res.body);
    std::string line1, line2;
    if (!std::getline(in, line1)) {
        out.error = "fichier version vide";
        return out;
    }
    out.remoteVersion = stripV(line1);
    if (std::getline(in, line2)) {
        std::string hash = trim(line2);
        if (isHex64(hash)) {
            out.sha256 = toLower(hash);
        }
    }
    if (out.remoteVersion.empty()) {
        out.error = "fichier version invalide";
        return out;
    }
    out.reachable = true;
    out.newer = compareVersions(out.remoteVersion, currentVersion()) > 0;
    return out;
}

bool otaInstall(const Config& cfg, const std::string& expectedSha, const std::string& selfPath,
                std::string& error, const std::function<void(double)>& progress) {
    if (trim(cfg.otaRepo).empty()) {
        error = "depot OTA non configure";
        return false;
    }
    std::string repo = trim(cfg.otaRepo);
    std::string url = "https://github.com/" + repo + "/releases/latest/download/Alkuone.nro";
    std::string partPath = selfPath + ".part";
    std::string backupPath = selfPath + ".bak";

    DownloadResult dl = httpDownload(url, partPath, progress);
    if (!dl.ok) {
        error = dl.error;
        return false;
    }

    // Check the NRO header (magic "NRO0", at offset 0x10 or 0x00).
    std::vector<unsigned char> header;
    if (!readFileBytes(partPath, header, 0x40) || header.size() < 0x40) {
        std::remove(partPath.c_str());
        error = "fichier telecharge trop petit";
        return false;
    }
    bool magicOk = (header[0x10] == 'N' && header[0x11] == 'R' && header[0x12] == 'O' && header[0x13] == '0') ||
                   (header[0] == 'N' && header[1] == 'R' && header[2] == 'O' && header[3] == '0');
    if (!magicOk) {
        std::remove(partPath.c_str());
        error = "le fichier telecharge n'est pas un NRO";
        return false;
    }

    if (!expectedSha.empty()) {
        std::string actual;
        if (!sha256File(partPath, actual)) {
            std::remove(partPath.c_str());
            error = "lecture impossible pour verification SHA-256";
            return false;
        }
        if (toLower(actual) != toLower(expectedSha)) {
            std::remove(partPath.c_str());
            error = "SHA-256 incorrect (fichier corrompu ou different)";
            return false;
        }
    }

    // Backup the running NRO, then move the new one in place.
    std::remove(backupPath.c_str());
    if (fileExists(selfPath)) {
        if (std::rename(selfPath.c_str(), backupPath.c_str()) != 0) {
            std::remove(partPath.c_str());
            error = "impossible de sauvegarder l'ancien NRO";
            return false;
        }
    }
    if (std::rename(partPath.c_str(), selfPath.c_str()) != 0) {
        // Try to put the old file back.
        std::rename(backupPath.c_str(), selfPath.c_str());
        std::remove(partPath.c_str());
        error = "impossible de remplacer le NRO";
        return false;
    }
    return true;
}

} // namespace alkuone
