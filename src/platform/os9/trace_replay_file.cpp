// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
#include "trace_replay_file.hpp"
namespace globe {
namespace {
// Static, so reading a trace cannot fail for memory or change the heap being measured.
char g_text[kReplayMaxBytes];
} // namespace

TraceReplayFile read_trace_replay(const TimingLogFile& log) {
    FSSpec spec{};
    const OSErr found = log.sibling(kTraceReplayName, &spec);
    if (found == fnfErr)
        return {ReplayStatus::NoTrace, {}};
    short ref = 0;
    if (found != noErr || FSpOpenDF(&spec, fsRdPerm, &ref) != noErr)
        return {ReplayStatus::Unreadable, {}};
    long size = 0;
    ReplayStatus status = ReplayStatus::Unreadable;
    if (GetEOF(ref, &size) == noErr && size >= 0) {
        if (size > static_cast<long>(kReplayMaxBytes))
            status = ReplayStatus::TooLarge;
        else {
            long count = size;
            if ((size == 0 || FSRead(ref, &count, g_text) == noErr) && count == size)
                status = ReplayStatus::Ready;
        }
    }
    if (FSClose(ref) != noErr)
        status = ReplayStatus::Unreadable;
    if (status != ReplayStatus::Ready)
        return {status, {}};
    return {status, {g_text, normalize_line_ends(g_text, static_cast<std::size_t>(size))}};
}

} // namespace globe
