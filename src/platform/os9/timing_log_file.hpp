// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// The timing log's file (#254). Only timing builds compile this file: release builds write nothing.
// The owner approved this one file, in the folder that holds the application, for timing builds;
// that approval covers no preferences, caches or other locations.
#pragma once
#include <Files.h>
#include <cstdint>
#include <string_view>
namespace globe {

// SimpleText can open it; the host report reads it after a manual transfer.
inline constexpr unsigned char kTimingLogName[] = "\pPoodleEarth-timing.jsonl";

class TimingLogFile {
  public:
    // Finds the application's folder and the file in it; creates the file if it is missing and
    // ends a partial last line left by an earlier run. False, and the log stays off, if any step
    // fails (a locked volume, a full disk, a CD).
    bool open();
    // Appends the bytes in one write. Each append opens and closes the file, so whatever was
    // written before a crash stays on disk. On any error the log turns off for the rest of the run.
    bool append(std::string_view bytes);
    bool on() const { return on_; }
    // Another file in the same folder, once on(): FSMakeFSSpec's result (fnfErr if it is missing).
    OSErr sibling(const unsigned char* name, FSSpec* out) const {
        return FSMakeFSSpec(spec_.vRefNum, spec_.parID, const_cast<unsigned char*>(name), out);
    }
    // The memory partition the Process Manager reports for this program, in bytes (0 if unknown).
    std::uint32_t partition() const { return partition_; }

  private:
    FSSpec spec_{};
    bool on_ = false;
    std::uint32_t partition_ = 0;
};

} // namespace globe
