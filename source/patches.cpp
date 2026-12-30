#include "patches.hpp"

#include "fsutil.hpp"
#include "ota.hpp"
#include "paths.hpp"

#include <cstdio>
#include <sstream>

namespace alkuone {
namespace {

constexpr const char* kHostsBegin = "# >>> Alkuone";
constexpr const char* kHostsEnd = "# <<< Alkuone";

std::string buildHostsBlock(const std::string& ip) {
    // Atmosphere dns.mitm wildcards: '*' matches any characters, including dots.
    // The block is appended at the end of the file so it wins over earlier rules.
    return std::string(kHostsBegin) +
           " - redirects to the local Reboot server (generated block, do not edit)\n" +
           ip + " *.epicgames.com *.epicgames.dev *.fortnite.com *.unrealengine.com\n" +
           kHostsEnd + "\n";
}

// Remove our block from a hosts file.
std::string stripHostsBlock(const std::string& text) {
    std::string out = text;
    size_t begin = out.find(kHostsBegin);
    if (begin != std::string::npos) {
        size_t end = out.find(kHostsEnd, begin);
        if (end != std::string::npos) {
            end = out.find('\n', end);
            if (end == std::string::npos) {
                end = out.size();
            } else {
                ++end;
            }
            out.erase(begin, end - begin);
        } else {
            out.erase(begin);
        }
    }
    return out;
}

// Remove our block, then append the new block at the end.
std::string applyHostsBlock(const std::string& text, const std::string& ip) {
    std::string out = stripHostsBlock(text);
    while (!out.empty() && (out.back() == '\n' || out.back() == '\r' || out.back() == ' ')) {
        out.pop_back();
    }
    if (!out.empty()) {
        out += "\n";
    }
    out += buildHostsBlock(ip);
    return out;
}

// IP address currently written in our block of a hosts file, empty if no block.
std::string hostsBlockIp(const std::string& text) {
    size_t begin = text.find(kHostsBegin);
    if (begin == std::string::npos) {
        return "";
    }
    size_t lineStart = text.find('\n', begin);
    if (lineStart == std::string::npos) {
        return "";
    }
    ++lineStart;
    size_t lineEnd = text.find('\n', lineStart);
    std::string line = trim(text.substr(lineStart, lineEnd == std::string::npos ? std::string::npos : lineEnd - lineStart));
    size_t sp = line.find_first_of(" \t");
    return sp == std::string::npos ? line : line.substr(0, sp);
}

bool isHostsFile(const std::string& name) {
    return endsWith(toLower(name), ".txt");
}

bool installExefsFolder(const char* romfsDir, const char* destDir, int& count, std::string& err) {
    count = 0;
    auto entries = listDir(romfsDir);
    if (entries.empty()) {
        err = std::string("files not found in ") + romfsDir;
        return false;
    }
    if (!ensureDir(destDir)) {
        err = std::string("cannot create ") + destDir;
        return false;
    }
    for (const auto& name : listDir(destDir)) {
        removeFile(joinPath(destDir, name));
    }
    for (const auto& name : entries) {
        if (!endsWith(toLower(name), ".ips")) {
            continue;
        }
        if (!copyFile(joinPath(romfsDir, name), joinPath(destDir, name))) {
            err = std::string("cannot copy: ") + name;
            return false;
        }
        ++count;
    }
    return count > 0;
}

int expectedExefsCount(const char* romfsDir) {
    int n = 0;
    for (const auto& name : listDir(romfsDir)) {
        if (endsWith(toLower(name), ".ips")) {
            ++n;
        }
    }
    return n;
}

bool dirHasRomfsFiles(const char* romfsDir, const char* destDir) {
    auto entries = listDir(romfsDir);
    if (entries.empty()) {
        return false;
    }
    int seen = 0;
    for (const auto& name : entries) {
        if (!endsWith(toLower(name), ".ips")) {
            continue;
        }
        if (!fileExists(joinPath(destDir, name))) {
            return false;
        }
        ++seen;
    }
    return seen > 0;
}

bool hostsInstalled(const std::string& ip) {
    bool any = false;
    for (const auto& name : listDir(kHostsDir)) {
        if (!isHostsFile(name)) {
            continue;
        }
        std::string text;
        if (!readFile(joinPath(kHostsDir, name), text)) {
            continue;
        }
        std::string blockIp = hostsBlockIp(text);
        std::string lower = toLower(name);
        bool important = lower == "default.txt" || lower == "emummc.txt" || lower == "sysmmc.txt" ||
                         startsWith(lower, "emummc_");
        if (!blockIp.empty() && blockIp == ip) {
            any = true;
        } else if (important) {
            // These files take priority over default.txt, they must carry our block too.
            return false;
        }
    }
    return any;
}

bool hasToken(const std::string& text, const std::string& token) {
    size_t pos = 0;
    while ((pos = text.find(token, pos)) != std::string::npos) {
        bool startOk = (pos == 0 || text[pos - 1] == ' ' || text[pos - 1] == '\t' || text[pos - 1] == '\n' ||
                        text[pos - 1] == '\r');
        size_t end = pos + token.size();
        bool endOk = (end == text.size() || text[end] == ' ' || text[end] == '\t' || text[end] == '\n' ||
                      text[end] == '\r');
        if (startOk && endOk) {
            return true;
        }
        pos += 1;
    }
    return false;
}

bool commandLineInstalledLocal(const Config& cfg) {
    std::string text;
    if (!readFile(kUeCommandLinePath, text)) {
        return false;
    }
    return hasToken(text, "-AUTH_TYPE=epic") &&
           hasToken(text, "-AUTH_LOGIN=" + effectiveUsername(cfg)) &&
           hasToken(text, "-AUTH_PASSWORD=" + effectivePassword(cfg));
}

bool commandLineInstalledEpic() {
    std::string text;
    if (!readFile(kUeCommandLinePath, text)) {
        return false;
    }
    return hasToken(text, "-AUTH_TYPE=exchangecode") &&
           hasToken(text, "-AUTH_LOGIN=unused") &&
           hasToken(text, "-AuthClient=3f69e56c7649492c8cc29f1af08a8a12") &&
           hasToken(text, "-AuthSecret=b51ee9cb12234f50a69efa67ef53812e");
}

bool selectedVersionFiles(const Config& cfg, std::vector<std::string>& files) {
    files.clear();
    if (trim(cfg.patchVersion).empty() || toLower(trim(cfg.patchVersion)) == "all") {
        return false;
    }
    for (const auto& v : availablePatchVersions()) {
        if (v.version == trim(cfg.patchVersion)) {
            files = v.files;
            return !files.empty();
        }
    }
    return false;
}

bool fortnitePatchesInstalled(const Config& cfg, int& expected) {
    std::vector<std::string> files;
    if (selectedVersionFiles(cfg, files)) {
        expected = static_cast<int>(files.size());
        for (const auto& f : files) {
            if (!fileExists(joinPath(kFortnitePatchDir, f))) {
                return false;
            }
        }
        return true;
    }
    expected = expectedExefsCount(kRomfsFortniteDir);
    return dirHasRomfsFiles(kRomfsFortniteDir, kFortnitePatchDir);
}

bool installFortniteForConfig(const Config& cfg, int& installed, std::string& err) {
    std::vector<std::string> files;
    if (selectedVersionFiles(cfg, files)) {
        installed = 0;
        if (!ensureDir(kFortnitePatchDir)) {
            err = std::string("cannot create ") + kFortnitePatchDir;
            return false;
        }
        for (const auto& name : listDir(kFortnitePatchDir)) {
            removeFile(joinPath(kFortnitePatchDir, name));
        }
        for (const auto& f : files) {
            if (!copyFile(joinPath(kRomfsFortniteDir, f), joinPath(kFortnitePatchDir, f))) {
                err = "cannot copy: " + f;
                return false;
            }
            ++installed;
        }
        return installed > 0;
    }
    return installExefsFolder(kRomfsFortniteDir, kFortnitePatchDir, installed, err);
}

bool writeCommandLineLine(const std::string& line, std::string& error) {
    if (!ensureDir(kUeCommandLineDir)) {
        error = std::string("cannot create ") + kUeCommandLineDir;
        return false;
    }
    // Keep the original command line once, so Restore can bring it back.
    if (!fileExists(kCmdLineBackupPath)) {
        if (fileExists(kUeCommandLinePath)) {
            if (!copyFile(kUeCommandLinePath, kCmdLineBackupPath)) {
                error = "cannot back up UECommandLine.txt";
                return false;
            }
        } else if (!writeFile(kCmdLineBackupPath, kDefaultCommandLine)) {
            error = "cannot write the UECommandLine.txt backup";
            return false;
        }
    }
    if (!writeFile(kUeCommandLinePath, line)) {
        error = "cannot write UECommandLine.txt";
        return false;
    }
    return true;
}

} // namespace

bool isEpicMode(const Config& cfg) {
    return toLower(trim(cfg.playMode)) == "epic";
}

const std::vector<PatchVersion>& availablePatchVersions() {
    static std::vector<PatchVersion> versions = []() {
        std::vector<PatchVersion> list;
        std::string text;
        if (!readFile(kRomfsVersionsPath, text)) {
            return list;
        }
        std::istringstream in(text);
        std::string line;
        while (std::getline(in, line)) {
            line = trim(line);
            if (line.empty() || line[0] == '#') {
                continue;
            }
            std::istringstream ls(line);
            PatchVersion pv;
            if (!(ls >> pv.version)) {
                continue;
            }
            std::string file;
            while (ls >> file) {
                pv.files.push_back(file);
            }
            if (!pv.files.empty()) {
                list.push_back(pv);
            }
        }
        return list;
    }();
    return versions;
}

std::string latestPatchVersion() {
    const auto& versions = availablePatchVersions();
    std::string latest;
    for (const auto& v : versions) {
        if (latest.empty() || compareVersions(v.version, latest) > 0) {
            latest = v.version;
        }
    }
    return latest;
}

std::string installedPatchVersion() {
    const auto dirFiles = listDir(kFortnitePatchDir);
    if (dirFiles.empty()) {
        return "";
    }
    const auto romfsFiles = listDir(kRomfsFortniteDir);
    if (dirFiles.size() == romfsFiles.size()) {
        bool all = true;
        for (const auto& f : romfsFiles) {
            if (!fileExists(joinPath(kFortnitePatchDir, f))) {
                all = false;
                break;
            }
        }
        if (all) {
            return "all";
        }
    }
    for (const auto& v : availablePatchVersions()) {
        if (v.files.size() != dirFiles.size()) {
            continue;
        }
        bool match = true;
        for (const auto& f : v.files) {
            if (!fileExists(joinPath(kFortnitePatchDir, f))) {
                match = false;
                break;
            }
        }
        if (match) {
            return v.version;
        }
    }
    return "";
}

long long patchVersionSizeBytes(const std::string& version) {
    const std::string v = trim(version);
    if (!v.empty() && toLower(v) != "all") {
        for (const auto& pv : availablePatchVersions()) {
            if (pv.version == v) {
                long long total = 0;
                for (const auto& f : pv.files) {
                    const long long sz = fileSize(joinPath(kRomfsFortniteDir, f));
                    if (sz > 0) {
                        total += sz;
                    }
                }
                return total;
            }
        }
        return 0;
    }
    long long total = 0;
    for (const auto& name : listDir(kRomfsFortniteDir)) {
        if (endsWith(toLower(name), ".ips")) {
            const long long sz = fileSize(joinPath(kRomfsFortniteDir, name));
            if (sz > 0) {
                total += sz;
            }
        }
    }
    return total;
}

std::string selectedPatchLabel(const Config& cfg) {
    std::string v = trim(cfg.patchVersion);
    if (v.empty() || toLower(v) == "all") {
        return "All versions";
    }
    return v;
}

std::string effectiveUsername(const Config& cfg) {
    std::string user = trim(cfg.username);
    if (user.empty()) {
        user = "Player";
    }
    if (cfg.password.empty()) {
        user += "@projectreboot.dev";
    }
    return user;
}

std::string effectivePassword(const Config& cfg) {
    return cfg.password.empty() ? "Rebooted" : cfg.password;
}

std::string buildCommandLine(const Config& cfg) {
    // Same arguments as Reboot Launcher's createRebootArgs() for a client,
    // with the Switch uproject path already used by FortniteSwitchLatestLauncher.
    std::string line = "../../../FortniteGame/FortniteGame.uproject -skippatchcheck";
    line += " -epicapp=Fortnite -epicenv=Prod -epiclocale=en-us -epicportal -nobe";
    line += " -AUTH_LOGIN=" + effectiveUsername(cfg);
    line += " -AUTH_PASSWORD=" + effectivePassword(cfg);
    line += " -AUTH_TYPE=epic";
    std::string extra = trim(cfg.customArgs);
    if (!extra.empty()) {
        line += " " + extra;
    }
    return line;
}

std::string buildEpicCommandLine(const Config& cfg, const std::string& exchangeCode) {
    // Same arguments as FortniteSwitchLatestLauncher 1.0.3 when playing on the
    // official Epic Games servers with an Epic account (exchange code auth).
    std::string line = "../../../FortniteGame/FortniteGame.uproject -skippatchcheck";
    line += " -epicapp=Fortnite -epicenv=Prod -epiclocale=en-us -epicportal -nobe";
    if (!exchangeCode.empty()) {
        line += " -AUTH_PASSWORD=" + exchangeCode;
        line += " -AUTH_LOGIN=unused";
        line += " -AUTH_TYPE=exchangecode";
        line += " -AuthClient=3f69e56c7649492c8cc29f1af08a8a12";
        line += " -AuthSecret=b51ee9cb12234f50a69efa67ef53812e";
    }
    std::string extra = trim(cfg.customArgs);
    if (!extra.empty()) {
        line += " " + extra;
    }
    return line;
}

bool installHosts(const std::string& serverIp, std::string& error) {
    if (!isValidIPv4(serverIp)) {
        error = "adresse IPv4 invalide: " + serverIp;
        return false;
    }
    if (!ensureDir(kHostsDir)) {
        error = std::string("cannot create ") + kHostsDir;
        return false;
    }
    bool defaultWritten = false;
    for (const auto& name : listDir(kHostsDir)) {
        if (!isHostsFile(name)) {
            continue;
        }
        std::string path = joinPath(kHostsDir, name);
        std::string text;
        if (!readFile(path, text)) {
            text.clear();
        }
        if (!writeFile(path, applyHostsBlock(text, serverIp))) {
            error = "cannot write: " + path;
            return false;
        }
        if (toLower(name) == "default.txt") {
            defaultWritten = true;
        }
    }
    if (!defaultWritten) {
        std::string text;
        if (!readFile(kHostsDefaultPath, text)) {
            text.clear();
        }
        if (!writeFile(kHostsDefaultPath, applyHostsBlock(text, serverIp))) {
            error = std::string("cannot write: ") + kHostsDefaultPath;
            return false;
        }
    }
    return true;
}

bool removeHosts(std::string& error) {
    if (!dirExists(kHostsDir)) {
        return true;
    }
    for (const auto& name : listDir(kHostsDir)) {
        if (!isHostsFile(name)) {
            continue;
        }
        std::string path = joinPath(kHostsDir, name);
        std::string text;
        if (!readFile(path, text) || text.find(kHostsBegin) == std::string::npos) {
            continue;
        }
        std::string out = stripHostsBlock(text);
        while (!out.empty() && (out.back() == '\n' || out.back() == '\r' || out.back() == ' ')) {
            out.pop_back();
        }
        if (!out.empty()) {
            out += "\n";
        }
        if (!writeFile(path, out)) {
            error = "cannot write: " + path;
            return false;
        }
    }
    return true;
}

bool installCommandLine(const Config& cfg, std::string& error) {
    return writeCommandLineLine(buildCommandLine(cfg), error);
}

InstallOutcome installAll(const Config& cfg) {
    InstallOutcome out;
    std::string err;
    if (!isValidIPv4(cfg.serverIp)) {
        out.log.push_back("Invalid server address: " + cfg.serverIp);
        return out;
    }
    // Official FortPatcher-NX IPS files (from their all_patches.zip release), copied as-is
    // or filtered to the selected Fortnite version.
    if (!installFortniteForConfig(cfg, out.fortniteIps, err)) {
        out.log.push_back("Fortnite patches: FAILED - " + err);
        return out;
    }
    out.log.push_back("Fortnite patches (NSO): " + std::to_string(out.fortniteIps) + " IPS files · " +
                      selectedPatchLabel(cfg));

    if (!installExefsFolder(kRomfsCaDir, kCaPatchDir, out.caIps, err)) {
        out.log.push_back("SSL CA bypass: FAILED - " + err);
        return out;
    }
    out.log.push_back("SSL CA bypass (ssl sysmodule): " + std::to_string(out.caIps) + " firmwares");

    if (!installExefsFolder(kRomfsNifmDir, kNifmPatchDir, out.nifmIps, err)) {
        out.log.push_back("NIFM patch: FAILED - " + err);
        return out;
    }
    out.log.push_back("NIFM patch (connection test): " + std::to_string(out.nifmIps) + " firmwares");

    if (!installHosts(cfg.serverIp, err)) {
        out.log.push_back("Hosts file: FAILED - " + err);
        return out;
    }
    out.log.push_back("Hosts: Epic domains -> " + cfg.serverIp);

    if (!installCommandLine(cfg, err)) {
        out.log.push_back("Command line: FAILED - " + err);
        return out;
    }
    out.log.push_back("Command line: account " + effectiveUsername(cfg));
    out.ok = true;
    return out;
}

InstallOutcome installEpic(const Config& cfg, const std::string& exchangeCode) {
    InstallOutcome out;
    std::string err;
    if (!installFortniteForConfig(cfg, out.fortniteIps, err)) {
        out.log.push_back("Fortnite patches: FAILED - " + err);
        return out;
    }
    out.log.push_back("Fortnite patches (NSO): " + std::to_string(out.fortniteIps) + " IPS files · " +
                      selectedPatchLabel(cfg));

    if (dirExists(kCaPatchDir)) {
        if (!removeDirRecursive(kCaPatchDir)) {
            out.log.push_back("SSL CA bypass: cannot remove");
            return out;
        }
        out.log.push_back("SSL CA bypass: removed (official servers)");
    } else {
        out.log.push_back("SSL CA bypass: not present (official servers)");
    }
    if (dirExists(kNifmPatchDir)) {
        if (!removeDirRecursive(kNifmPatchDir)) {
            out.log.push_back("NIFM patch: cannot remove");
            return out;
        }
        out.log.push_back("NIFM patch: removed (official servers)");
    } else {
        out.log.push_back("NIFM patch: not present (official servers)");
    }
    if (!removeHosts(err)) {
        out.log.push_back("Hosts file: FAILED - " + err);
        return out;
    }
    out.log.push_back("Hosts: local redirection removed");

    if (!writeCommandLineLine(buildEpicCommandLine(cfg, exchangeCode), err)) {
        out.log.push_back("Command line: FAILED - " + err);
        return out;
    }
    out.log.push_back(exchangeCode.empty() ? "Command line: official mode (Epic account required)"
                                           : "Command line: Epic sign-in token");
    out.ok = true;
    return out;
}

PatchStatus checkStatus(const Config& cfg) {
    PatchStatus st;
    st.caExpected = expectedExefsCount(kRomfsCaDir);
    st.nifmExpected = expectedExefsCount(kRomfsNifmDir);
    st.fortnite = fortnitePatchesInstalled(cfg, st.fortniteExpected);
    st.ca = dirHasRomfsFiles(kRomfsCaDir, kCaPatchDir);
    st.nifm = dirHasRomfsFiles(kRomfsNifmDir, kNifmPatchDir);
    st.hosts = isValidIPv4(cfg.serverIp) && hostsInstalled(cfg.serverIp);
    if (isEpicMode(cfg)) {
        st.cmdline = commandLineInstalledEpic();
    } else {
        st.cmdline = isValidIPv4(cfg.serverIp) && commandLineInstalledLocal(cfg);
    }
    return st;
}

std::vector<std::string> restoreAll() {
    std::vector<std::string> log;
    const char* dirs[] = {kFortnitePatchDir, kCaPatchDir, kNifmPatchDir};
    const char* labels[] = {"Fortnite patches", "SSL CA bypass", "NIFM patch"};
    for (int i = 0; i < 3; ++i) {
        if (dirExists(dirs[i])) {
            if (removeDirRecursive(dirs[i])) {
                log.push_back(std::string(labels[i]) + ": removed");
            } else {
                log.push_back(std::string(labels[i]) + ": cannot remove");
            }
        } else {
            log.push_back(std::string(labels[i]) + ": not present");
        }
    }

    std::string err;
    if (!removeHosts(err)) {
        log.push_back("Hosts: " + err);
    } else {
        log.push_back("Hosts: redirection removed");
    }

    if (fileExists(kCmdLineBackupPath)) {
        if (copyFile(kCmdLineBackupPath, kUeCommandLinePath)) {
            removeFile(kCmdLineBackupPath);
            log.push_back("Command line: original restored");
        } else {
            log.push_back("Command line: cannot restore");
        }
    } else {
        log.push_back("Command line: no backup");
    }
    return log;
}

} // namespace alkuone
