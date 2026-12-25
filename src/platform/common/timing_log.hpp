// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// The evidence log of Classic timing builds (#254): one JSON object per line, appended to a file
// beside the application so a session's numbers reach the host without being copied off the
// screen. This part builds and queues the lines. It never allocates and never reads a clock: the
// front end passes every value in, and writes the queue to disk only between measured intervals.
//
// Every line starts {"v":1,"run":"<id>","seq":<n>,"kind":"<kind>"; seq counts from 0 within a run,
// so the reader can tell a missing line from one that was never written. Kinds: "launch" first,
// "settle" once per finished refinement, "drag" once per released drag that drew frames, "quit"
// last. A log whose run has no "quit" line is
// inconclusive: the program crashed, was killed, or was still running when the file was copied.
#pragma once
#include "settle_timer.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>
namespace globe {

inline constexpr int kTimingLogVersion = 1;

// One line being built. Keys are the caller's literals and are written as given; text values are
// escaped. A line that outgrows its buffer is marked overflowed and is never committed, so every
// line that reaches the file is whole.
class TimingRecord {
  public:
    static constexpr std::size_t kCapacity = 512;
    TimingRecord(std::string_view run, std::uint32_t seq, std::string_view kind) {
        put("{\"v\":");
        digits(kTimingLogVersion);
        text("run", run);
        number("seq", seq);
        text("kind", kind);
    }
    TimingRecord& number(std::string_view key, std::uint64_t value) {
        name(key);
        digits(value);
        return *this;
    }
    TimingRecord& flag(std::string_view key, bool value) {
        name(key);
        put(value ? "true" : "false");
        return *this;
    }
    // Quotes and backslashes are escaped; control characters and bytes over 0x7f become \u00XX.
    TimingRecord& text(std::string_view key, std::string_view value) {
        name(key);
        put("\"");
        for (const char c : value) {
            const unsigned byte = static_cast<unsigned char>(c);
            if (c == '"' || c == '\\') {
                put("\\");
                put(std::string_view(&c, 1));
            } else if (byte < 0x20U || byte > 0x7eU) {
                constexpr char hex[] = "0123456789abcdef";
                const char escaped[] = {'\\', 'u', '0', '0', hex[byte >> 4U], hex[byte & 15U]};
                put(std::string_view(escaped, sizeof escaped));
            } else
                put(std::string_view(&c, 1));
        }
        put("\"");
        return *this;
    }
    // Closes the object and ends the line. Empty if the line did not fit.
    std::string_view finish() {
        put("}\n");
        return overflow_ ? std::string_view{} : std::string_view(text_.data(), size_);
    }

  private:
    void name(std::string_view key) {
        put(",\"");
        put(key);
        put("\":");
    }
    void digits(std::uint64_t value) {
        char reversed[20];
        int n = 0;
        do {
            reversed[n++] = static_cast<char>('0' + value % 10);
            value /= 10;
        } while (value);
        while (n)
            put(std::string_view(&reversed[--n], 1));
    }
    void put(std::string_view s) {
        if (overflow_ || s.size() > kCapacity - size_) {
            overflow_ = true;
            return;
        }
        for (const char c : s)
            text_[size_++] = c;
    }
    std::array<char, kCapacity> text_{};
    std::size_t size_ = 0;
    bool overflow_ = false;
};

// The lines of one run waiting to be written. A line that does not fit in the queue, or did not
// fit in its own buffer, is dropped and counted; its seq is still used, so the reader sees a gap.
class TimingLog {
  public:
    static constexpr std::size_t kCapacity = 8192;
    // The run identifier: the launch's wall-clock second and a free-running counter's low 32 bits
    // in hex, for example "1797163200-00a1b2c3". Two launches in the same second still differ.
    void start(std::int64_t unix_seconds, std::uint32_t counter) {
        run_size_ = 0;
        auto value = static_cast<std::uint64_t>(unix_seconds < 0 ? 0 : unix_seconds);
        char reversed[20];
        int n = 0;
        do {
            reversed[n++] = static_cast<char>('0' + value % 10);
            value /= 10;
        } while (value);
        while (n)
            run_[run_size_++] = reversed[--n];
        run_[run_size_++] = '-';
        constexpr char hex[] = "0123456789abcdef";
        for (unsigned digit = 0; digit < 8; ++digit)
            run_[run_size_++] = hex[(counter >> (28U - 4U * digit)) & 15U];
        seq_ = 0;
        size_ = 0;
        dropped_ = 0;
    }
    std::string_view run() const { return std::string_view(run_.data(), run_size_); }
    TimingRecord record(std::string_view kind) { return TimingRecord(run(), seq_++, kind); }
    // Finishes the line and queues it; false if it was dropped.
    bool commit(TimingRecord& record) {
        const auto line = record.finish();
        if (line.empty() || line.size() > kCapacity - size_) {
            ++dropped_;
            return false;
        }
        for (const char c : line)
            queue_[size_++] = c;
        return true;
    }
    // The queued lines, oldest first, to be written in one append and then cleared.
    std::string_view pending() const { return std::string_view(queue_.data(), size_); }
    void clear_pending() { size_ = 0; }
    std::uint32_t dropped() const { return dropped_; }

  private:
    std::array<char, 32> run_{};
    std::size_t run_size_ = 0;
    std::uint32_t seq_ = 0;
    std::array<char, kCapacity> queue_{};
    std::size_t size_ = 0;
    std::uint32_t dropped_ = 0;
};

// What a settle record holds besides the settle time and unknown events, which come from the
// SettleTimer.
struct SettleCounts {
    std::uint64_t copy_ms = 0, max_turn_ms = 0, max_step_ms = 0;
    std::uint64_t bands = 0, names = 0, cities = 0;
    int pane_width = 0, pane_height = 0;
};

// Queues one settle record: `t_ms` since launch, the timer's settle time and unknown-event count,
// and the counts. The front end calls it only when SettleTimer::settle returned true.
inline bool log_settle_record(TimingLog& log, std::uint64_t t_ms, const SettleTimer& settle,
                              const SettleCounts& counts) {
    auto record = log.record("settle");
    record.number("t_ms", t_ms)
        .number("settle_ms", settle.settled_ms())
        .number("copy_ms", counts.copy_ms)
        .number("max_turn_ms", counts.max_turn_ms)
        .number("max_step_ms", counts.max_step_ms)
        .number("bands", counts.bands)
        .number("names", counts.names)
        .number("cities", counts.cities)
        .number("pane_width",
                static_cast<std::uint64_t>(counts.pane_width < 0 ? 0 : counts.pane_width))
        .number("pane_height",
                static_cast<std::uint64_t>(counts.pane_height < 0 ? 0 : counts.pane_height))
        .number("unknown_events", settle.unknown_count());
    return log.commit(record);
}

// One held drag, from press to release (#346). The front end already keeps these for the window
// title and clears them at each press. `frame_*` time whole frames: render, conversion, names into
// the GWorld and the copy to the window. A frame is counted when it was drawn, not when it was due.
struct DragCounts {
    bool country_names = false; // the setting, and there are names to show
    unsigned cadence = 0;       // drag frames per selection of names
    std::uint64_t frames = 0, frame_us = 0, frame_max_us = 0;
    std::uint64_t name_frames = 0, selections = 0; // frames drawn with names; full selections
    std::uint64_t place_us = 0, draw_us = 0;       // selecting or moving the names; drawing them
};

// Queues one drag record at release. It only fills memory: the next settle or wait writes it.
inline bool log_drag_record(TimingLog& log, std::uint64_t t_ms, const DragCounts& counts) {
    auto record = log.record("drag");
    record.number("t_ms", t_ms)
        .flag("country_names", counts.country_names)
        .number("cadence", counts.cadence)
        .number("frames", counts.frames)
        .number("frame_us", counts.frame_us)
        .number("frame_max_us", counts.frame_max_us)
        .number("name_frames", counts.name_frames)
        .number("selections", counts.selections)
        .number("place_us", counts.place_us)
        .number("draw_us", counts.draw_us);
    return log.commit(record);
}

} // namespace globe
