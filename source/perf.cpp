#include "perf.hpp"

#include "logger.hpp"
#include "views.hpp"

#include <malloc.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <vector>

namespace alkuone::perf {
namespace {

using Clock = std::chrono::steady_clock;

Clock::time_point gStart{};
bool gStarted = false;
bool gFirstFrameLogged = false;
bool gInteractiveLogged = false;
double gFirstFrameMs = 0.0;
double gInteractiveMs = 0.0;
Clock::time_point gLastTick{};
std::vector<float> gDeltas;
constexpr size_t kWindow = 300;
// Rolling average for the Diagnostics page (last 120 rendered frames).
std::vector<float> gRecent;
double gRecentSum = 0.0;
double gAvgMs = 0.0;
constexpr size_t kRecentWindow = 120;

} // namespace

void start() {
    if (gStarted) {
        return;
    }
    gStarted = true;
    gStart = Clock::now();
}

long long msSinceStart() {
    if (!gStarted) {
        return 0;
    }
    return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - gStart).count();
}

void noteFirstFrame() {
    if (gFirstFrameLogged) {
        return;
    }
    gFirstFrameLogged = true;
    gFirstFrameMs = static_cast<double>(msSinceStart());
    char buf[96];
    std::snprintf(buf, sizeof(buf), "PERF startup first_frame_ms=%lld", msSinceStart());
    traceLog(buf);
}

void noteInteractive() {
    if (gInteractiveLogged) {
        return;
    }
    gInteractiveLogged = true;
    gInteractiveMs = static_cast<double>(msSinceStart());
    char buf[96];
    std::snprintf(buf, sizeof(buf), "PERF startup ui_interactive_ms=%lld", msSinceStart());
    traceLog(buf);
}

void onFrame() {
    const Clock::time_point now = Clock::now();
    if (gLastTick.time_since_epoch().count() != 0) {
        const float ms = std::chrono::duration<float, std::milli>(now - gLastTick).count();
        // Rendered frames only: an idle run loop waits for input and is not a frame.
        if (ms < 100.0f) {
            gRecent.push_back(ms);
            gRecentSum += ms;
            if (gRecent.size() > kRecentWindow) {
                gRecentSum -= gRecent.front();
                gRecent.erase(gRecent.begin());
            }
            gAvgMs = gRecentSum / static_cast<double>(gRecent.size());
            gDeltas.push_back(ms);
            if (gDeltas.size() >= kWindow) {
                std::vector<float> sorted = gDeltas;
                std::sort(sorted.begin(), sorted.end());
                double sum = 0.0;
                for (float d : sorted) {
                    sum += d;
                }
                const float avg = static_cast<float>(sum / static_cast<double>(sorted.size()));
                const float p95 = sorted[static_cast<size_t>(static_cast<float>(sorted.size()) * 0.95f)];
                const float mx = sorted.back();
                char buf[176];
                std::snprintf(buf, sizeof(buf),
                              "PERF frames n=%zu avg_ms=%.2f p95_ms=%.2f max_ms=%.2f avg_fps=%.1f",
                              sorted.size(), avg, p95, mx, avg > 0.0f ? 1000.0f / avg : 0.0f);
                traceLog(buf);
                gDeltas.clear();
            }
        }
    }
    gLastTick = now;
}

MemoryInfo memoryInfo() {
    MemoryInfo info;
    struct mallinfo mi = mallinfo();
    info.heapUsed = static_cast<long long>(mi.uordblks);
    info.heapArena = static_cast<long long>(mi.arena);
    int smallCount = 0;
    vk::keyartCacheStats(smallCount, info.keyartSmall, info.keyartLarge);
    return info;
}

void logMemory(const char* tag) {
    const MemoryInfo info = memoryInfo();
    int smallCount = static_cast<int>(info.keyartSmall / (320 * 180 * 4));
    char buf[256];
    std::snprintf(buf, sizeof(buf),
                  "PERF memory %s heap_used=%lld heap_arena=%lld keyart_small=%d small_bytes=%lld large_bytes=%lld total_used=%lld",
                  tag, info.heapUsed, info.heapArena, smallCount, info.keyartSmall, info.keyartLarge,
                  info.heapUsed + info.keyartSmall + info.keyartLarge);
    traceLog(buf);
}

double avgFrameMs() {
    return gAvgMs;
}

double startupFirstFrameMs() {
    return gFirstFrameMs;
}

double startupInteractiveMs() {
    return gInteractiveMs;
}

void noteStage(const char* name, long long ms) {
    char buf[128];
    std::snprintf(buf, sizeof(buf), "PERF stage %s ms=%lld", name, ms);
    traceLog(buf);
}

} // namespace alkuone::perf
