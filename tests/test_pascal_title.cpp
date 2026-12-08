// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// The Classic timing title never grows past a Pascal string (#256).
#include "check.hpp"
#include "pascal_title.hpp"
#include <cstdint>
#include <limits>
#include <string>
using namespace globe;
int main() {
    {
        PascalTitle t;
        t.put("Poodle Earth ");
        t.number(60);
        t.put(" bands, ");
        t.number(0);
        t.put(" ms");
        CHECK(t.text() == "Poodle Earth 60 bands, 0 ms");
        const unsigned char* p = t.str255();
        CHECK(p[0] == t.length() && p[1] == 'P');
    }
    {
        // The largest number has all 20 digits.
        PascalTitle t;
        t.number(std::numeric_limits<std::uint64_t>::max());
        CHECK(t.text() == "18446744073709551615");
    }
    {
        // The title the G4 showed when the old code crashed: 128 characters.
        PascalTitle t;
        t.put("Poodle Earth ");
        t.number(60);
        t.put(" bands, ");
        t.number(1726);
        t.put(" ms, copy ");
        t.number(829);
        t.put(" ms, turn ");
        t.number(42);
        t.put(" ms, step ");
        t.number(18);
        t.put(" ms, names ");
        t.number(32);
        t.put(", cities ");
        t.number(16);
        t.put(", placed ");
        t.number(16);
        t.put("/");
        t.number(1256);
        t.put("us, draw ");
        t.number(49440);
        t.put("us, ev ");
        t.number(4);
        t.put("x");
        t.number(5);
        CHECK(t.length() == 128);
        CHECK(t.text() == "Poodle Earth 60 bands, 1726 ms, copy 829 ms, turn 42 ms, step 18 ms, "
                          "names 32, cities 16, placed 16/1256us, draw 49440us, ev 4x5");
    }
    {
        // Every counter at its largest, and the unknown-event part: cut at 255, nothing beyond.
        PascalTitle t;
        const auto big = std::numeric_limits<std::uint64_t>::max();
        t.put("Poodle Earth ");
        for (int i = 0; i < 16; ++i) {
            t.number(big);
            t.put(" ms, label ");
        }
        CHECK(t.length() == PascalTitle::kMaxLength);
        CHECK(t.str255()[0] == 255);
        t.put("more");
        t.number(big);
        CHECK(t.length() == PascalTitle::kMaxLength);
        // A number that does not fit is cut, not written past the end.
        PascalTitle near;
        near.put(std::string(250, 'a'));
        near.number(1234567890);
        CHECK(near.length() == 255 && near.text().substr(250) == "12345");
    }
    return TEST_MAIN_RESULT();
}
