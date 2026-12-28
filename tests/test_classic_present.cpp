// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
#include "check.hpp"
#include "classic_present.hpp"
#include "retained_frame.hpp"
#include <array>
using namespace globe;

static void held_repaint() {
    constexpr std::uint64_t generation = 4;
    ClassicPresentation presentation;
    int live = 1, retained = 0, visible = 0, conversions = 0;
    const auto capture = [&] {
        ++conversions;
        retained = live;
        presentation.captured_image();
    };
    // The two rules as src/platform/os9/main.cpp asks them.
    const auto uncover = [&](bool held, bool foreground) {
        switch (retained_repaint(held, foreground && !presentation.pending(generation),
                                 presentation.has_image())) {
        case RetainedRepaint::LeaveBackground:
            break;
        case RetainedRepaint::Convert:
            capture();
            [[fallthrough]];
        case RetainedRepaint::Replay:
            visible = retained;
            break;
        }
    };
    const auto release = [&](bool dirty, bool redraw, bool can_present) {
        if (retained_publish_on_release(true, false, dirty, redraw, can_present))
            presentation.request(generation);
    };
    uncover(true, true);
    CHECK(visible == 0 && conversions == 0);
    uncover(false, true);
    CHECK(visible == 1 && retained == 1 && conversions == 1);

    // The live frame advances while a drag is held. Exposing it would overwrite the GWorld.
    live = 2;
    visible = 0;
    uncover(true, true);
    CHECK(visible == 1 && retained == 1 && conversions == 1);

    // A completed capture serves an uncover during sliced submission without moving its cursor.
    presentation.request(generation);
    CHECK(presentation.begin(generation, 65));
    presentation.submitted(generation);
    const int first = presentation.first();
    uncover(false, true);
    CHECK(visible == 1 && retained == 1 && conversions == 1);
    CHECK(presentation.active(generation) && presentation.first() == first);

    // Cancelled submission or refused resize leaves the old image intact. Committed resize
    // installs a blank GWorld; a failed first lock cannot approve it.
    presentation.cancel();
    uncover(false, false);
    CHECK(visible == 1 && retained == 1 && conversions == 1);
    presentation.invalidate_image();
    visible = 0;
    uncover(false, false);
    CHECK(visible == 0 && conversions == 1);
    uncover(true, true);
    CHECK(visible == 0 && conversions == 1);

    // An overlay command while held coalesces with the refined frame for one new capture.
    capture();
    live = 3;
    const auto overlay = retained_reshow(true, false);
    if (overlay == RetainedReshow::Convert)
        capture();
    CHECK(overlay == RetainedReshow::Defer);
    CHECK(retained == 2 && conversions == 2 && !presentation.pending(generation));
    release(overlay == RetainedReshow::Defer, false, true);
    CHECK(presentation.needs_capture(generation));
    capture();
    CHECK(presentation.begin(generation, 65));
    uncover(false, true);
    CHECK(visible == 3 && retained == 3 && conversions == 3);

    presentation.cancel();
    release(true, true, true);   // redraw will capture
    release(true, false, false); // wait for resume
    release(false, false, true);
    CHECK(!presentation.pending(generation));
    release(true, false, true); // refinement with no overlay request
    CHECK(presentation.needs_capture(generation));
}

int main() {
    held_repaint();
    ClassicPresentation q;
    std::array<int, 65> frame{}, snapshot{}, screen{};
    frame.fill(1);
    q.request(1);
    CHECK(q.begin(1, 65));
    snapshot = frame;
    // A newer image arrives while the first immutable snapshot is being submitted.
    frame.fill(2);
    q.request(1);
    CHECK(!q.begin(1, 65));
    unsigned bands = 0;
    while (q.active(1)) {
        CHECK(q.end() - q.first() <= 32);
        for (int y = q.first(); y < q.end(); ++y)
            screen[y] = snapshot[y];
        q.submitted(1);
        ++bands;
    }
    CHECK(bands == 3);
    for (auto p : screen)
        CHECK(p == 1);
    CHECK(q.needs_capture(1));
    snapshot = frame;
    CHECK(q.begin(1, 65));
    while (q.active(1)) {
        for (int y = q.first(); y < q.end(); ++y)
            screen[y] = snapshot[y];
        q.submitted(1);
    }
    CHECK(!q.pending(1));
    for (auto p : screen)
        CHECK(p == 2);
    q.request(2);
    CHECK(!q.begin(1, 65));
    CHECK(!q.begin(2, 0));
    CHECK(q.begin(2, 65));
    q.request(3); // new camera invalidates unfinished old rows
    CHECK(!q.active(2));
    q.submitted(2);
    CHECK(q.needs_capture(3));
    CHECK(q.begin(3, 65));
    CHECK(q.first() == 0);
    q.cancel(); // resize/disposal
    CHECK(!q.pending(3));
    // Slice height follows the machine. Start at 32 rows; fast copies at most double it each time
    // (up to the whole frame), slow ones shrink it (never below 8); the slices still cover every
    // row once.
    {
        ClassicPresentation t;
        CHECK(t.rows_per_slice() == 32);
        t.request(1);
        CHECK(t.begin(1, 480));
        CHECK(t.end() - t.first() == 32);
        t.tune(32, 0, 6); // instant: double
        CHECK(t.rows_per_slice() == 64);
        t.tune(64, 1, 6); // 1 ms for 64 rows would allow 384: capped at twice
        CHECK(t.rows_per_slice() == 128);
        t.tune(128, 3, 6); // exactly on budget scaled: 256 allowed, doubled cap 256
        CHECK(t.rows_per_slice() == 256);
        t.tune(256, 12, 6); // too slow: halve
        CHECK(t.rows_per_slice() == 128);
        t.tune(128, 1000, 6); // very slow: the floor
        CHECK(t.rows_per_slice() == 8);
        t.tune(0, 5, 6);
        t.tune(8, 5, 0); // ignored
        CHECK(t.rows_per_slice() == 8);
        int covered = 0;
        for (int i = 0; i < 4; ++i) {
            t.tune(t.rows_per_slice(), 0, 6);
        }
        CHECK(t.rows_per_slice() == 128);
        while (t.active(1)) {
            CHECK(t.first() == covered);
            covered = t.end();
            t.submitted(1);
        }
        CHECK(covered == 480);
        // A slice never runs past the frame, however tall.
        ClassicPresentation big;
        for (int i = 0; i < 12; ++i)
            big.tune(big.rows_per_slice(), 0, 6);
        CHECK(big.rows_per_slice() == 4096);
        big.request(1);
        CHECK(big.begin(1, 300) && big.first() == 0 && big.end() == 300);
        big.submitted(1);
        CHECK(!big.active(1));
    }
    // OS 9 copies [first,end), tunes from that copy's elapsed time, THEN acknowledges it.
    // Tuning must never change which rows submitted() acknowledges (#74).
    for (int height : {1, 31, 65, 480, 481}) {
        for (bool fast : {false, true}) {
            ClassicPresentation t;
            std::array<unsigned, 481> visits{};
            t.request(7);
            CHECK(t.begin(7, height));
            unsigned slices = 0;
            while (t.active(7) && ++slices < 1000) {
                const int first = t.first(), end = t.end();
                for (int y = first; y < end; ++y)
                    ++visits[static_cast<unsigned>(y)];
                // Exercise growth, shrinkage and a partial final slice in the real call order.
                const auto elapsed = fast ? 0U : (slices % 3 == 0 ? 1U : 20U);
                t.tune(end - first, elapsed, 6);
                CHECK(t.first() == first && t.end() == end);
                t.submitted(7);
                CHECK(t.first() == end);
            }
            CHECK(!t.pending(7));
            for (int y = 0; y < height; ++y)
                CHECK(visits[static_cast<unsigned>(y)] == 1);
        }
    }
    return TEST_MAIN_RESULT();
}
