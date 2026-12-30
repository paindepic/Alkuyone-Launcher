#include "fsutil.hpp"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

namespace alkuone {

bool ensureDir(const std::string& path) {
    if (path.empty()) {
        return false;
    }
    std::string cur;
    size_t i = 0;
    if (path.rfind("sdmc:/", 0) == 0) {
        cur = "sdmc:/";
        i = 6;
    } else if (path[0] == '/') {
        cur = "/";
        i = 1;
    }
    while (i <= path.size()) {
        size_t slash = path.find('/', i);
        std::string part = path.substr(i, slash == std::string::npos ? std::string::npos : slash - i);
        if (!part.empty()) {
            if (!cur.empty() && cur.back() != '/') {
                cur += '/';
            }
            cur += part;
            struct stat st;
            if (stat(cur.c_str(), &st) != 0) {
                if (mkdir(cur.c_str(), 0777) != 0 && errno != EEXIST) {
                    return false;
                }
            } else if (!S_ISDIR(st.st_mode)) {
                return false;
            }
        }
        if (slash == std::string::npos) {
            break;
        }
        i = slash + 1;
    }
    return dirExists(path);
}

bool fileExists(const std::string& path) {
    struct stat st;
    return stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

bool dirExists(const std::string& path) {
    struct stat st;
    return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

long long fileSize(const std::string& path) {
    struct stat st;
    if (stat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) {
        return -1;
    }
    return static_cast<long long>(st.st_size);
}

bool readFile(const std::string& path, std::string& out) {
    std::vector<unsigned char> bytes;
    if (!readFileBytes(path, bytes)) {
        return false;
    }
    out.assign(bytes.begin(), bytes.end());
    return true;
}

bool readFileBytes(const std::string& path, std::vector<unsigned char>& out, size_t maxBytes) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) {
        return false;
    }
    out.clear();
    unsigned char buf[8192];
    for (;;) {
        size_t want = sizeof(buf);
        if (maxBytes > 0 && out.size() + want > maxBytes) {
            want = maxBytes - out.size();
        }
        if (want == 0) {
            break;
        }
        size_t got = std::fread(buf, 1, want, f);
        if (got == 0) {
            break;
        }
        out.insert(out.end(), buf, buf + got);
        if (maxBytes > 0 && out.size() >= maxBytes) {
            break;
        }
    }
    bool ok = std::ferror(f) == 0;
    std::fclose(f);
    return ok;
}

bool writeFile(const std::string& path, const std::string& data) {
    std::vector<unsigned char> bytes(data.begin(), data.end());
    return writeFileBytes(path, bytes);
}

bool writeFileBytes(const std::string& path, const std::vector<unsigned char>& data) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) {
        return false;
    }
    bool ok = data.empty() || std::fwrite(data.data(), 1, data.size(), f) == data.size();
    ok = (std::fclose(f) == 0) && ok;
    return ok;
}

bool copyFile(const std::string& src, const std::string& dst) {
    std::vector<unsigned char> bytes;
    if (!readFileBytes(src, bytes)) {
        return false;
    }
    return writeFileBytes(dst, bytes);
}

bool removeFile(const std::string& path) {
    if (unlink(path.c_str()) == 0) {
        return true;
    }
    struct stat st;
    return stat(path.c_str(), &st) != 0;
}

bool removeDirRecursive(const std::string& path) {
    if (!dirExists(path)) {
        return true;
    }
    DIR* d = opendir(path.c_str());
    if (d) {
        struct dirent* ent;
        while ((ent = readdir(d)) != nullptr) {
            std::string name = ent->d_name;
            if (name == "." || name == "..") {
                continue;
            }
            std::string full = joinPath(path, name);
            struct stat st;
            if (stat(full.c_str(), &st) == 0 && S_ISDIR(st.st_mode)) {
                removeDirRecursive(full);
            } else {
                unlink(full.c_str());
            }
        }
        closedir(d);
    }
    return rmdir(path.c_str()) == 0;
}

std::vector<std::string> listDir(const std::string& path) {
    std::vector<std::string> names;
    DIR* d = opendir(path.c_str());
    if (!d) {
        return names;
    }
    struct dirent* ent;
    while ((ent = readdir(d)) != nullptr) {
        std::string name = ent->d_name;
        if (name == "." || name == "..") {
            continue;
        }
        names.push_back(name);
    }
    closedir(d);
    std::sort(names.begin(), names.end());
    return names;
}

std::string joinPath(const std::string& dir, const std::string& name) {
    if (dir.empty()) {
        return name;
    }
    if (dir.back() == '/') {
        return dir + name;
    }
    return dir + "/" + name;
}

std::string parentDir(const std::string& path) {
    size_t pos = path.find_last_of('/');
    if (pos == std::string::npos) {
        return "";
    }
    return path.substr(0, pos);
}

std::string baseName(const std::string& path) {
    size_t pos = path.find_last_of('/');
    if (pos == std::string::npos) {
        return path;
    }
    return path.substr(pos + 1);
}

bool endsWith(const std::string& s, const std::string& suffix) {
    return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

bool startsWith(const std::string& s, const std::string& prefix) {
    return s.size() >= prefix.size() && s.compare(0, prefix.size(), prefix) == 0;
}

std::string trim(const std::string& s) {
    size_t a = 0;
    while (a < s.size() && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) {
        ++a;
    }
    size_t b = s.size();
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) {
        --b;
    }
    return s.substr(a, b - a);
}

std::string toLower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

} // namespace alkuone
