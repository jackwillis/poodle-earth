// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// A tiny bounded formatter into a caller's buffer. The floppy build avoids linking printf with
// floating point (about 150 KB). Text that does not fit is cut; the buffer always stays terminated.
#pragma once
#include "globe/geometry.hpp"
#include <cmath>
#include <cstddef>
#include <string_view>
namespace globe {
struct FixedText {
    char* out;
    std::size_t size, at = 0;
    FixedText(char* buffer, std::size_t n) : out(buffer), size(n) {
        if (size > 0)
            out[0] = '\0';
    }
    void add(std::string_view s) {
        for (const char c : s) {
            if (at + 1 >= size)
                break;
            out[at++] = c;
        }
        if (size > 0)
            out[at] = '\0';
    }
    void add(const char* s) { add(std::string_view(s)); }
    void add(unsigned long v) {
        char digits[24];
        int n = 0;
        do {
            digits[n++] = static_cast<char>('0' + v % 10);
            v /= 10;
        } while (v != 0 && n < 23);
        while (n > 0 && at + 1 < size)
            out[at++] = digits[--n];
        if (size > 0)
            out[at] = '\0';
    }
    // value with `decimals` digits after the point, rounded, never negative.
    void add_fixed(double value, int decimals) {
        unsigned long scale = 1;
        for (int i = 0; i < decimals; ++i)
            scale *= 10;
        const auto scaled = static_cast<unsigned long>(
            std::floor(std::fabs(value) * static_cast<double>(scale) + 0.5));
        add(scaled / scale);
        if (decimals > 0) {
            add(".");
            const unsigned long fraction = scaled % scale;
            for (unsigned long d = scale / 10; d > 1 && fraction < d; d /= 10)
                add("0");
            add(fraction);
        }
    }
    // "39.02 N, 125.75 E": two decimals, ASCII hemisphere letters (no degree sign, #84).
    void add_lat_lon(LatLon q) {
        add_fixed(q.lat_deg, 2);
        add(q.lat_deg >= 0 ? " N, " : " S, ");
        add_fixed(q.lon_deg, 2);
        add(q.lon_deg >= 0 ? " E" : " W");
    }
    std::string_view view() const { return {out, at}; }
};
} // namespace globe
