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
// The const char* overload avoids a temporary std::string at the call site,
// so the allocator's own constructor/destructor pair manages the buffer.
void addLog(LogSource source, const std::string& message);
void addLog(LogSource source, const char* message);

// Append a timestamped line to the sdmc log file only (not shown in the UI).
// Used for fine-grained startup traces that would otherwise flood the log view.
void traceLog(const std::string& message);

// Startup trace for crash diagnosis: raw writes to
// sdmc:/switch/Alkuone/startup_trace.txt with no heap allocation and no
// stdio, active from traceStartupBegin() to traceStartupEnd(). The last line
// shows the last step reached even when the crash is inside the allocator or
// a log call.
void traceStartupBegin();
void traceStartup(const char* tag);
void traceStartupEnd();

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
