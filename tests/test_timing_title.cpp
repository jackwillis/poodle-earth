// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// The Classic timing title as show_timing() builds it (#254): long titles with the unknown-event
// and "log off" notes stay within the Pascal string. The old code wrote into a 128-byte array with
// no bound on its numbers and kept only 11 digits of each.
#include "check.hpp"
#include "timing_title.hpp"
#include <cstdint>
#include <limits>
#include <string>
using namespace globe;
int main() {
    {
        // An ordinary title with both notes.
        PascalTitle t;
        timing_title(t, {60, 1726, 829, 42, 18, 32, 16, 4, 1200, 3400, 15, 3, false});
        CHECK(t.text() == "Poodle Earth 60 bands, 1726 ms, copy 829 ms, turn 42 ms, step 18 ms, "
                          "names 32, cities 16, placed 4/1200us, draw 3400us, ev 15x3, log off");
        CHECK(t.str255()[0] == t.length());
    }
    {
        // Neither note when there was no unknown event and the log is on.
        PascalTitle t;
        timing_title(t, {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 99, 0, true});
        CHECK(t.text() == "Poodle Earth 1 bands, 2 ms, copy 3 ms, turn 4 ms, step 5 ms, names 6, "
                          "cities 7, placed 8/9us, draw 10us");
    }
    {
        // A refused terrain start (#266) is noted after the drawing time, before the event note.
        PascalTitle t;
        timing_title(t, {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 15, 3, true, 2});
        CHECK(t.text() == "Poodle Earth 1 bands, 2 ms, copy 3 ms, turn 4 ms, step 5 ms, names 6, "
                          "cities 7, placed 8/9us, draw 10us, grid refused 2, ev 15x3");
    }
    {
        // Drag-frame names (#346): frames/selections/placement+drawing time, shown only after a
        // drag drew names, and before the refusal and event notes.
        PascalTitle t;
        timing_title(t, {1, 2,    3, 4,  5,  6,   7,    8,  9,      10,   15,
                         3, true, 2, 40, 10, 900, 1800, 40, 120000, 9000, 4});
        CHECK(t.text() == "Poodle Earth 1 bands, 2 ms, copy 3 ms, turn 4 ms, step 5 ms, names 6, "
                          "cities 7, placed 8/9us, draw 10us, drag 40/10/900+1800us, "
                          "frame 3000/9000us, cad 4, grid refused 2, ev 15x3");
    }
    {
        // Longer than the old 128-byte buffer: every number whole (12 digits, past the old 11-digit
        // cut), both notes at the end, and the length byte right.
        PascalTitle t;
        const std::uint64_t n = 123456789012ULL;
        timing_title(t, {n, n, n, n, n, n, n, n, n, n, 4000000000U, 4000000000U, false});
        CHECK(t.length() > 128);
        CHECK(t.text().find("Poodle Earth 123456789012 bands, 123456789012 ms,") == 0);
        CHECK(t.text().ends_with(", ev 4000000000x4000000000, log off"));
        CHECK(t.str255()[0] == t.length());
    }
    {
        // Every value at its largest. Since the name placement and drawing times joined the title,
        // the whole text is longer than 255 characters. The owner accepted this on 2026-12-23: the
        // title is cut at 255 and never written past it, and the counts come first.
        PascalTitle t;
        const auto big = std::numeric_limits<std::uint64_t>::max();
        const auto most = std::numeric_limits<unsigned>::max();
        timing_title(t, {big, big, big, big, big, big, big, big, big, big, most, most, false});
        const std::string b = "18446744073709551615", u = std::to_string(most);
        const std::string whole = "Poodle Earth " + b + " bands, " + b + " ms, copy " + b +
                                  " ms, turn " + b + " ms, step " + b + " ms, names " + b +
                                  ", cities " + b + ", placed " + b + "/" + b + "us, draw " + b +
                                  "us, ev " + u + "x" + u + ", log off";
        CHECK(whole.size() > PascalTitle::kMaxLength);
        CHECK(t.length() == PascalTitle::kMaxLength);
        CHECK(t.text() == whole.substr(0, PascalTitle::kMaxLength));
        CHECK(t.str255()[0] == 255);
    }
    {
        // Appended after a nearly full title, the notes are cut at 255, never written past it.
        PascalTitle t;
        t.put(std::string(240, 'a'));
        timing_title(t, {60, 1726, 829, 42, 18, 32, 16, 4, 1200, 3400, 15, 3, false});
        CHECK(t.length() == PascalTitle::kMaxLength);
        CHECK(t.text().substr(240) == "Poodle Earth 60");
        CHECK(t.str255()[0] == 255);
    }
    return TEST_MAIN_RESULT();
}
