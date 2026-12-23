// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// The shared retained-frame rules, over every input. The expected values are written out, not
// recomputed, so a change to a rule has to change this table too.
#include "check.hpp"
#include "retained_frame.hpp"
using namespace globe;
int main() {
    using R = RetainedRepaint;
    // held, may_convert, has_image -> repaint
    struct Repaint {
        bool held, may_convert, has_image;
        R expected;
    };
    constexpr Repaint repaints[] = {
        {false, false, false, R::LeaveBackground}, // e.g. a capture pending, nothing approved
        {false, false, true, R::Replay},
        {false, true, false, R::Convert},
        {false, true, true, R::Convert},
        {true, false, false, R::LeaveBackground},
        {true, false, true, R::Replay},
        {true, true, false, R::LeaveBackground}, // held never converts the working frame
        {true, true, true, R::Replay},
    };
    for (const auto& c : repaints)
        CHECK(retained_repaint(c.held, c.may_convert, c.has_image) == c.expected);

    using S = RetainedReshow;
    CHECK(retained_reshow(true, false) == S::Defer);
    CHECK(retained_reshow(true, true) == S::Defer);
    CHECK(retained_reshow(false, true) == S::AwaitRedraw);
    CHECK(retained_reshow(false, false) == S::Convert);

    // Release publishes only work that is ahead, with no render pending, on a presentable surface,
    // after a held drag or once the view has left the moving stage.
    unsigned published = 0;
    for (int bits = 0; bits < 32; ++bits) {
        const bool was_held = (bits & 1) != 0, moving = (bits & 2) != 0, ahead = (bits & 4) != 0,
                   redraw = (bits & 8) != 0, can_present = (bits & 16) != 0;
        const bool expected = ahead && !redraw && can_present && (was_held || !moving);
        const bool got = retained_publish_on_release(was_held, moving, ahead, redraw, can_present);
        CHECK(got == expected);
        published += got ? 1 : 0;
    }
    CHECK(published == 3); // held+moving, held+settled, unheld+settled
    CHECK(retained_publish_on_release(true, true, true, false, true));   // released mid-move
    CHECK(!retained_publish_on_release(false, true, true, false, true)); // a click while moving
    CHECK(retained_publish_on_release(true, false, true, false, true));  // job already finished
    return TEST_MAIN_RESULT();
}
