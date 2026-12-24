// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// When the Classic front end's refinement settled, for the timing title and log (#254). A
// refinement starts the timer; the first settle of that refinement takes the time, once. Anything
// else only reads it: an event the program does not know refreshes the title to show its code, and
// must not count as a settle (it once did, which took the time early and hid the real settle).
#pragma once
#include <cstdint>
namespace globe {

class SettleTimer {
  public:
    void start(std::uint64_t now_ms) {
        start_ms_ = now_ms;
        pending_ = true;
    }
    // Whether the current refinement has yet to settle. False before any refinement.
    bool pending() const { return pending_; }
    // Takes the settle time if the current refinement has not settled yet. True exactly once per
    // start; the caller titles and logs the settle only then.
    bool settle(std::uint64_t now_ms) {
        if (!pending_)
            return false;
        settled_ms_ = now_ms - start_ms_;
        pending_ = false;
        return true;
    }
    // The last refinement's settle time: from start to settle, in milliseconds.
    std::uint64_t settled_ms() const { return settled_ms_; }
    // An event code the program does not handle, kept for the title. Never a settle.
    void unknown_event(unsigned code) {
        last_unknown_ = code;
        ++unknown_count_;
    }
    unsigned last_unknown() const { return last_unknown_; }
    unsigned unknown_count() const { return unknown_count_; }

  private:
    std::uint64_t start_ms_ = 0, settled_ms_ = 0;
    bool pending_ = false;
    unsigned last_unknown_ = 0, unknown_count_ = 0;
};

} // namespace globe
