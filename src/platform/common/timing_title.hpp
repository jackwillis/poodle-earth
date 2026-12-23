// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// The Classic timing build's window title (#254, #256): the last settle's numbers, then the
// unknown-event and "log off" notes when they apply. Built in a PascalTitle, so a long title is cut
// at 255 characters and never written past its buffer.
#pragma once
#include "pascal_title.hpp"
#include <cstdint>
namespace globe {

struct TimingTitleCounts {
    std::uint64_t bands = 0, settle_ms = 0, copy_ms = 0, max_turn_ms = 0, max_step_ms = 0;
    std::uint64_t names = 0, cities = 0;
    std::uint64_t placements = 0, max_place_us = 0, draw_us = 0; // name placement and drawing
    unsigned last_unknown = 0, unknown_count = 0;
    bool log_on = true;
    unsigned terrain_refusals = 0; // refused refinement starts (#266); last, so it may be omitted
    // Drag-frame country names (#346): frames drawn, selections, and their microseconds.
    std::uint64_t drag_frames = 0, drag_placements = 0, drag_place_us = 0, drag_draw_us = 0;
    // Whole drag frames (#346): count, total and longest microseconds, and the selection cadence.
    std::uint64_t frames = 0, frame_total_us = 0, frame_max_us = 0;
    unsigned cadence = 0;
};

inline void timing_title(PascalTitle& title, const TimingTitleCounts& c) {
    title.put("Poodle Earth ");
    title.number(c.bands);
    title.put(" bands, ");
    title.number(c.settle_ms);
    title.put(" ms, copy ");
    title.number(c.copy_ms);
    title.put(" ms, turn ");
    title.number(c.max_turn_ms);
    title.put(" ms, step ");
    title.number(c.max_step_ms);
    title.put(" ms, names ");
    title.number(c.names);
    title.put(", cities ");
    title.number(c.cities);
    title.put(", placed ");
    title.number(c.placements);
    title.put("/");
    title.number(c.max_place_us);
    title.put("us, draw ");
    title.number(c.draw_us);
    title.put("us");
    if (c.drag_frames != 0) {
        title.put(", drag ");
        title.number(c.drag_frames);
        title.put("/");
        title.number(c.drag_placements);
        title.put("/");
        title.number(c.drag_place_us);
        title.put("+");
        title.number(c.drag_draw_us);
        title.put("us");
    }
    if (c.frames != 0) {
        title.put(", frame ");
        title.number(c.frame_total_us / c.frames);
        title.put("/");
        title.number(c.frame_max_us);
        title.put("us, cad ");
        title.number(c.cadence);
    }
    if (c.terrain_refusals != 0) {
        title.put(", grid refused ");
        title.number(c.terrain_refusals);
    }
    if (c.unknown_count != 0) {
        title.put(", ev ");
        title.number(c.last_unknown);
        title.put("x");
        title.number(c.unknown_count);
    }
    if (!c.log_on)
        title.put(", log off");
}

} // namespace globe
