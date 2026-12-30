#pragma once

// Lightweight on-device performance telemetry written to alkuone.log (PERF
// lines): startup time to the first frame and to the interactive UI, frame
// pacing windows, and memory after the key art caches are filled.

namespace alkuone::perf {

// Marks the start of main(); call once before anything else.
void start();
long long msSinceStart();

// Called from the main loop after the first presented frame.
void noteFirstFrame();
// Called from the first run-loop tick once the UI can react to input.
void noteInteractive();

// Called once per run-loop iteration (tickFrame). Logs a stats line every
// 300 rendered frames (idle waits are not counted).
void onFrame();

// Logs heap use and key art texture bytes with `tag`.
void logMemory(const char* tag);

// Mean interval of the last rendered frames in milliseconds (0 until measured).
double avgFrameMs();

} // namespace alkuone::perf
