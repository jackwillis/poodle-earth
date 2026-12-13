// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
#include "timing_log_file.hpp"
#include <Processes.h>
namespace globe {

bool TimingLogFile::open() {
    on_ = false;
    ProcessSerialNumber self{0, kCurrentProcess};
    FSSpec app{};
    ProcessInfoRec info{};
    info.processInfoLength = sizeof info;
    info.processName = nullptr;
    info.processAppSpec = &app;
    if (GetProcessInformation(&self, &info) != noErr)
        return false;
    partition_ = info.processSize;
    // The file goes in the application's own folder (its parent directory on its volume).
    const OSErr found =
        FSMakeFSSpec(app.vRefNum, app.parID, const_cast<unsigned char*>(kTimingLogName), &spec_);
    if (found == fnfErr) {
        if (FSpCreate(&spec_, 'ttxt', 'TEXT', smSystemScript) != noErr)
            return false;
    } else if (found != noErr)
        return false;
    on_ = true;
    // A write cut short in an earlier run leaves a partial last line. End it, so this run's first
    // record starts a line of its own and the partial one is reported, not merged into it.
    short ref = 0;
    if (FSpOpenDF(&spec_, fsRdWrPerm, &ref) != noErr) {
        on_ = false;
        return false;
    }
    long size = 0, count = 1;
    char last = '\n';
    bool ok = GetEOF(ref, &size) == noErr;
    if (ok && size > 0)
        ok = SetFPos(ref, fsFromStart, size - 1) == noErr && FSRead(ref, &count, &last) == noErr;
    if (ok && last != '\n') {
        count = 1;
        last = '\n';
        ok = SetFPos(ref, fsFromLEOF, 0) == noErr && FSWrite(ref, &count, &last) == noErr;
    }
    if (FSClose(ref) != noErr || !ok)
        on_ = false;
    return on_;
}

bool TimingLogFile::append(std::string_view bytes) {
    if (!on_)
        return false;
    if (bytes.empty())
        return true;
    short ref = 0;
    if (FSpOpenDF(&spec_, fsWrPerm, &ref) != noErr) {
        on_ = false;
        return false;
    }
    long count = static_cast<long>(bytes.size());
    const bool ok = SetFPos(ref, fsFromLEOF, 0) == noErr &&
                    FSWrite(ref, &count, bytes.data()) == noErr &&
                    count == static_cast<long>(bytes.size());
    if (FSClose(ref) != noErr || !ok)
        on_ = false;
    return on_;
}

} // namespace globe
