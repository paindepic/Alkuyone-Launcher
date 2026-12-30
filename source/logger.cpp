#include "logger.hpp"

#include "fsutil.hpp"
#include "paths.hpp"

#include <chrono>
#include <cstdio>
#include <ctime>
#include <fcntl.h>
#include <mutex>
#include <sys/stat.h>
#include <unistd.h>

namespace alkuone {
namespace {

constexpr size_t kMaxEntries = 400;
// Log rotation: at most 2 files (alkuone.log and alkuone.log.old), each capped
// at 256 KB. When the current file reaches the cap it replaces the old one.
constexpr long long kMaxLogBytes = 256 * 1024;
std::mutex gMutex;
std::mutex gFileMutex;
std::vector<LogEntry> gEntries;

// Startup trace: each marker opens, writes and closes the file, so its size is
// committed to the SD card right away (a marker on a file left open when the
// process stops is lost). Constant-initialised, so a marker works before any
// static constructor.
bool gTraceActive = false;
char gTracePath[96] = {};

// Write one marker line: "L<id>.<stage>" for a log call, ">stage" otherwise.
void rawMark(int id, const char* stage) {
    if (!gTraceActive) {
        return;
    }
    char buf[64];
    int n = 0;
    if (id > 0) {
        char digits[10];
        int d = 0;
        int v = id;
        do {
            digits[d++] = static_cast<char>('0' + (v % 10));
            v /= 10;
        } while (v > 0);
        buf[n++] = 'L';
        while (d > 0) {
            buf[n++] = digits[--d];
        }
        buf[n++] = '.';
    } else {
        buf[n++] = '>';
    }
    for (const char* p = stage; *p != '\0' && n < 62; ++p) {
        buf[n++] = *p;
    }
    buf[n++] = '\n';
    const int fd = ::open(gTracePath, O_WRONLY | O_CREAT | O_APPEND, 0666);
    if (fd < 0) {
        return;
    }
    const ssize_t written = ::write(fd, buf, static_cast<size_t>(n));
    (void)written;
    ::close(fd);
}

void rotateIfNeeded(const std::string& path) {
    struct stat st {};
    if (stat(path.c_str(), &st) != 0 || st.st_size < kMaxLogBytes) {
        return;
    }
    const std::string oldPath = path + ".old";
    removeFile(oldPath);
    std::rename(path.c_str(), oldPath.c_str());
}

// Append one line to sdmc:/switch/Alkuone/alkuone.log so a crash at startup
// still leaves the last step reached. `id` is the addLog call number for the
// startup trace, 0 for traceLog.
void appendLogFile(const std::string& line, int id = 0) {
    static bool dirReady = false;
    std::lock_guard<std::mutex> lock(gFileMutex);
    rawMark(id, "flock");
    if (!dirReady) {
        dirReady = ensureDir(kAppDir);
    }
    const std::string path = joinPath(kAppDir, "alkuone.log");
    rawMark(id, "fpath");
    rotateIfNeeded(path);
    rawMark(id, "frotate");
    FILE* f = std::fopen(path.c_str(), "ab");
    if (!f && !dirReady) {
        // The SD card may not have been ready on the first write: try the folder again.
        dirReady = ensureDir(kAppDir);
        f = std::fopen(path.c_str(), "ab");
    }
    if (!f) {
        rawMark(id, "fopenfail");
        return;
    }
    rawMark(id, "fopen");
    std::fwrite(line.data(), 1, line.size(), f);
    std::fputc('\n', f);
    rawMark(id, "fwrite");
    std::fflush(f);
    rawMark(id, "fflush");
    std::fclose(f);
    rawMark(id, "fclose");
}

std::string nowTimestamp() {
    auto now = std::chrono::system_clock::now();
    std::time_t tt = std::chrono::system_clock::to_time_t(now);
    std::tm tmBuf{};
    localtime_r(&tt, &tmBuf);
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%02d:%02d:%02d", tmBuf.tm_hour, tmBuf.tm_min, tmBuf.tm_sec);
    return buf;
}

} // namespace

const char* logSourceName(LogSource source) {
    switch (source) {
        case LogSource::BACKEND:
            return "Backend";
        case LogSource::PATCHES:
            return "Patches";
        case LogSource::LAUNCHER:
        default:
            return "Launcher";
    }
}

void traceLog(const std::string& message) {
    std::string fileLine = "[" + nowTimestamp() + "] [Trace] " + message;
    for (char& ch : fileLine) {
        if (ch == '\n' || ch == '\r') {
            ch = ' ';
        }
    }
    appendLogFile(fileLine);
}

void traceStartupBegin() {
    ensureDir(kAppDir);
    std::snprintf(gTracePath, sizeof(gTracePath), "%s/startup_trace.txt", kAppDir);
    ::remove(gTracePath);
    gTraceActive = true;
    rawMark(0, "trace.begin");
}

void traceStartup(const char* tag) {
    rawMark(0, tag);
}

void traceStartupEnd() {
    rawMark(0, "trace.end");
    gTraceActive = false;
}

void addLog(LogSource source, const std::string& message) {
    static int callNo = 0;
    const int id = ++callNo;
    rawMark(id, "enter");
    LogEntry entry;
    entry.source = source;
    entry.timestamp = nowTimestamp();
    rawMark(id, "ts");
    entry.message = message;

    std::string fileLine = "[" + entry.timestamp + "] [" + logSourceName(source) + "] " + message;
    for (char& ch : fileLine) {
        if (ch == '\n' || ch == '\r') {
            ch = ' ';
        }
    }
    rawMark(id, "line");
    appendLogFile(fileLine, id);
    rawMark(id, "file");

    std::lock_guard<std::mutex> lock(gMutex);
    rawMark(id, "lock");
    gEntries.push_back(entry);
    rawMark(id, "push");
    if (gEntries.size() > kMaxEntries) {
        gEntries.erase(gEntries.begin(), gEntries.begin() + static_cast<ptrdiff_t>(gEntries.size() - kMaxEntries));
    }
    rawMark(id, "done");
}

void addLog(LogSource source, const char* message) {
    addLog(source, std::string(message ? message : ""));
}

std::vector<LogEntry> getLogs(int sourceFilter, const std::string& textFilter) {
    std::string q = toLower(trim(textFilter));
    std::lock_guard<std::mutex> lock(gMutex);
    std::vector<LogEntry> out;
    out.reserve(gEntries.size());
    for (const auto& e : gEntries) {
        if (sourceFilter >= 0 && static_cast<int>(e.source) != sourceFilter) {
            continue;
        }
        if (!q.empty()) {
            std::string hay = toLower(e.message + " " + logSourceName(e.source));
            if (hay.find(q) == std::string::npos) {
                continue;
            }
        }
        out.push_back(e);
    }
    return out;
}

std::vector<LogEntry> getRecentLogs(size_t count) {
    std::lock_guard<std::mutex> lock(gMutex);
    if (gEntries.size() <= count) {
        return gEntries;
    }
    return std::vector<LogEntry>(gEntries.end() - static_cast<ptrdiff_t>(count), gEntries.end());
}

void clearLogs() {
    std::lock_guard<std::mutex> lock(gMutex);
    gEntries.clear();
}

bool exportLog(const std::string& destPath, const std::string& header) {
    std::string content = header;
    if (!content.empty() && content.back() != '\n') {
        content += '\n';
    }
    content += "\n===== alkuone.log =====\n";
    std::string logText;
    const std::string logPath = joinPath(kAppDir, "alkuone.log");
    if (readFile(logPath, logText) && !logText.empty()) {
        content += logText;
        if (content.back() != '\n') {
            content += '\n';
        }
        std::string oldText;
        if (readFile(logPath + ".old", oldText) && !oldText.empty()) {
            content += "\n===== alkuone.log.old =====\n" + oldText;
        }
    } else {
        // No log file yet: export the in-memory entries.
        std::lock_guard<std::mutex> lock(gMutex);
        for (const auto& e : gEntries) {
            content += "[" + e.timestamp + "] [" + logSourceName(e.source) + "] " + e.message + "\n";
        }
    }
    return writeFile(destPath, content);
}

} // namespace alkuone
