// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// Reads the trace a Classic timing build replays at launch (#381). Only timing builds compile this
// file; the owner approved a trace runner for test and timing builds, never for release builds.
#pragma once
#include "timing_log_file.hpp"
#include "trace_replay.hpp"
#include <cstdint>
#include <string_view>
namespace globe {

// Beside the application, like the log. tools/build-os9.sh looks for this name in release builds.
inline constexpr unsigned char kTraceReplayName[] = "\pPoodleEarth-trace.txt";

struct TraceReplayFile {
    // NoTrace, Unreadable or TooLarge; Ready means only that the text was read, not checked.
    ReplayStatus status = ReplayStatus::NoTrace;
    std::string_view text; // static storage, LF line ends; valid for the rest of the run
};
// Looks in the folder of `log`, which must be on.
TraceReplayFile read_trace_replay(const TimingLogFile& log);

} // namespace globe
