#pragma once

#include <string>
#include <vector>

namespace alkuone {

enum class LogSource {
    LAUNCHER = 0,
    BACKEND,
    PATCHES,
};

struct LogEntry {
    LogSource source = LogSource::LAUNCHER;
    std::string timestamp; // HH:MM:SS
    std::string message;
};

// Append a timestamped entry to the in-memory ring buffer (and sdmc log file).
void addLog(LogSource source, const std::string& message);

// Append a timestamped line to the sdmc log file only (not shown in the UI).
// Used for fine-grained startup traces that would otherwise flood the log view.
void traceLog(const std::string& message);

// Return all entries matching optional source (-1 = all) and case-insensitive substring filter.
std::vector<LogEntry> getLogs(int sourceFilter = -1, const std::string& textFilter = "");

// Return the last N entries across all sources.
std::vector<LogEntry> getRecentLogs(size_t count = 5);

// Clear in-memory log entries.
void clearLogs();

const char* logSourceName(LogSource source);

// Write a readable text report to destPath: header, then alkuone.log (and the
// previous rotated log when present). Falls back to the in-memory entries.
// Used by Diagnostics > Export log.
bool exportLog(const std::string& destPath, const std::string& header);

} // namespace alkuone
