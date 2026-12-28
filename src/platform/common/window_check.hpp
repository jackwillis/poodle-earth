// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// What the globe looks like in the real window, as checksums in the timing log (#256, #267). A
// replay whose trace starts with `check window` reads the window back and compares it with itself:
// an uncover must bring the same picture back, and a Find choice must show nothing before its own
// render. Two builds that replay the same trace can then be compared by their logs alone.
// Portable: the front end reads the pixels and says when. Release builds do not include this.
#pragma once
#include "globe/crc32.hpp"
#include "timing_log.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
namespace globe {

// One checksum a row, so that a difference can say which rows. Rows past the array are refused.
class WindowRows {
  public:
    static constexpr int kMaxRows = 1200;
    void clear() { rows_ = 0; }
    bool add(const std::uint8_t* bytes, std::size_t size) {
        if (rows_ == kMaxRows)
            return false;
        sums_[static_cast<std::size_t>(rows_++)] = crc32(bytes, size);
        return true;
    }
    int rows() const { return rows_; }
    // Order counts: the same rows elsewhere are another picture.
    std::uint32_t sum() const {
        std::uint32_t all = 2166136261U;
        for (int row = 0; row < rows_; ++row)
            all = (all ^ sums_[static_cast<std::size_t>(row)]) * 16777619U;
        return all;
    }
    struct Changed {
        int rows = 0, first = 0, last = 0; // first and last count from the top, from 0
    };
    // Rows that differ. Pictures of different heights differ in every row.
    Changed changed_from(const WindowRows& before) const {
        if (rows_ != before.rows_)
            return {rows_ > before.rows_ ? rows_ : before.rows_, 0, rows_ > 0 ? rows_ - 1 : 0};
        Changed changed;
        for (int row = 0; row < rows_; ++row) {
            const auto at = static_cast<std::size_t>(row);
            if (sums_[at] == before.sums_[at])
                continue;
            if (changed.rows++ == 0)
                changed.first = row;
            changed.last = row;
        }
        return changed;
    }

  private:
    std::array<std::uint32_t, kMaxRows> sums_{};
    int rows_ = 0;
};

// When the window was read. Damaged is the check's own control: the globe has just been painted
// over, so a reading that matches the one before it cannot see the window at all.
enum class WindowMoment : std::uint8_t { Settled, Covering, Damaged, Uncovered, Finding, Found };
inline const char* window_moment_name(WindowMoment moment) {
    switch (moment) {
    case WindowMoment::Settled:
        return "settled";
    case WindowMoment::Covering:
        return "covering";
    case WindowMoment::Damaged:
        return "damaged";
    case WindowMoment::Uncovered:
        return "uncovered";
    case WindowMoment::Finding:
        return "finding";
    case WindowMoment::Found:
        return "found";
    }
    return "unknown";
}
// Damaged, Uncovered and Found are compared with the Covering or Finding before them.
constexpr bool window_moment_compares(WindowMoment moment) {
    return moment == WindowMoment::Damaged || moment == WindowMoment::Uncovered ||
           moment == WindowMoment::Found;
}

// Why the window was read: which step of the trace asked, and in what state the program was. The
// judge works out from the trace which readings there must be, and misses none that is absent.
struct WindowReading {
    WindowMoment moment = WindowMoment::Settled;
    std::size_t line = 0; // of the trace; 0 for the wait that ends every replay
    bool held = false;    // a drag held the picture
    bool owed = false;    // a render was owed, so the picture on the screen was the old one
    int width = 0;        // of the globe; the rows are its height
};

// `before` is read only for a moment that compares.
inline bool log_window_record(TimingLog& log, std::uint64_t t_ms, const WindowReading& reading,
                              bool read, const WindowRows& now, const WindowRows& before,
                              std::uint64_t read_us) {
    auto record = log.record("window");
    record.number("t_ms", t_ms)
        .text("moment", window_moment_name(reading.moment))
        .number("line", reading.line)
        .flag("read", read)
        .flag("held", reading.held)
        .flag("owed", reading.owed)
        .number("width", static_cast<std::uint64_t>(reading.width))
        .number("rows", static_cast<std::uint64_t>(now.rows()))
        .number("sum", now.sum())
        .number("read_us", read_us);
    if (window_moment_compares(reading.moment)) {
        const auto changed = now.changed_from(before);
        record.number("changed", static_cast<std::uint64_t>(changed.rows))
            .number("first", static_cast<std::uint64_t>(changed.first))
            .number("last", static_cast<std::uint64_t>(changed.last));
    }
    return log.commit(record);
}

} // namespace globe
