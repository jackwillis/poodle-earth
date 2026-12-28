// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
#include "check.hpp"
#include "globe/framebuffer.hpp"
#include <algorithm>
#include <cstdint>
#include <vector>

using namespace globe;

// Marking and restoring work on whole bytes of the coverage bits where they can. Against a plain
// record of one flag per pixel: every start and end within a byte, widths that do not fill the last
// byte, clipped rows, reversed and out-of-range spans.
static void test_coverage_against_flags() {
    std::uint32_t state = 97;
    const auto random = [&state](int count) {
        state = state * 1664525U + 1013904223U;
        return static_cast<int>((state >> 8) % static_cast<std::uint32_t>(count));
    };
    for (const int width : {1, 7, 8, 9, 31, 64, 77}) {
        constexpr int kRows = 6;
        auto fb = Framebuffer::create(width, kRows);
        CHECK(fb.has_value());
        if (!fb)
            continue;
        std::vector<Rgb565> want(static_cast<std::size_t>(width) * kRows, 0);
        std::vector<bool> covered(want.size(), false);
        for (int i = 0; i < 4000; ++i) {
            const int y = random(kRows + 2) - 1, a = random(width + 6) - 3,
                      b = random(width + 6) - 3;
            const int first = random(kRows), end = first + random(kRows - first + 1);
            const auto color = static_cast<Rgb565>(random(65536));
            const bool mark = random(3) == 0;
            if (random(60) == 0) {
                const int row = random(kRows);
                fb->reset_coverage_row(row);
                for (int x = 0; x < width; ++x)
                    covered[static_cast<std::size_t>(row) * width + x] = false;
            }
            fb->clip_rows(first, end);
            fb->coverage(mark ? Framebuffer::Coverage::Mark : Framebuffer::Coverage::Uncovered);
            fb->fill_span(y, a, b, color);
            fb->coverage(Framebuffer::Coverage::Off);
            for (int x = std::max(0, std::min(a, b)); x <= std::min(width - 1, std::max(a, b));
                 ++x) {
                if (y < first || y >= end)
                    break;
                const auto p = static_cast<std::size_t>(y) * width + x;
                if (mark || !covered[p])
                    want[p] = color;
                if (mark)
                    covered[p] = true;
            }
            CHECK(std::equal(want.begin(), want.end(), fb->data()));
        }
    }
}

int main() {
    test_coverage_against_flags();
    static_assert(rgb565(255, 255, 255) == 0xFFFF, "white");
    static_assert(rgb565(0, 0, 0) == 0x0000, "black");
    static_assert(rgb565(255, 0, 0) == 0xF800, "red");
    static_assert(rgb565(0, 255, 0) == 0x07E0, "green");
    static_assert(rgb565(0, 0, 255) == 0x001F, "blue");

    CHECK(!Framebuffer::create(0, 10));
    CHECK(!Framebuffer::create(10, 0));
    CHECK(!Framebuffer::create(-1, 10));
    CHECK(!Framebuffer::create(Framebuffer::kMaxDimension + 1, 10));
    CHECK(!Framebuffer::create(10, Framebuffer::kMaxDimension + 1));

    auto created = Framebuffer::create(8, 4);
    CHECK(created.has_value());
    if (!created) {
        return 1;
    }
    Framebuffer fb = std::move(*created);
    CHECK(fb.width() == 8 && fb.height() == 4);
    CHECK(fb.byte_size() == 8U * 4U * 2U);
    // Newly created buffers are zeroed rather than uninitialized.
    CHECK(fb.pixel(0, 0) == 0 && fb.pixel(7, 3) == 0);

    fb.clear(0x1234);
    CHECK(fb.pixel(0, 0) == 0x1234 && fb.pixel(7, 3) == 0x1234);

    fb.set_pixel(3, 2, 0xFFFF);
    CHECK(fb.pixel(3, 2) == 0xFFFF);
    CHECK(fb.data()[2 * fb.stride() + 3] == 0xFFFF);
    CHECK(fb.pixel(2, 2) == 0x1234);

    // Out-of-range drawing is ignored and reads return 0; nothing is written outside the buffer.
    fb.set_pixel(-1, 0, 1);
    fb.set_pixel(0, -1, 1);
    fb.set_pixel(8, 0, 1);
    fb.set_pixel(0, 4, 1);
    CHECK(fb.pixel(-1, 0) == 0 && fb.pixel(8, 0) == 0 && fb.pixel(0, 4) == 0);
    int changed = 0;
    for (int i = 0; i < 8 * 4; ++i) {
        changed += fb.data()[i] != 0x1234 ? 1 : 0;
    }
    CHECK(changed == 1); // only the (3,2) pixel

    fb.clear(0);
    fb.fill_span(1, 6, 2, 0xAAAA); // reversed order
    CHECK(fb.pixel(1, 1) == 0 && fb.pixel(2, 1) == 0xAAAA && fb.pixel(6, 1) == 0xAAAA &&
          fb.pixel(7, 1) == 0);
    fb.fill_span(2, -50, 100, 0xBBBB); // clipped to the whole row
    CHECK(fb.pixel(0, 2) == 0xBBBB && fb.pixel(7, 2) == 0xBBBB);
    fb.fill_span(-1, 0, 7, 0xCCCC);
    fb.fill_span(4, 0, 7, 0xCCCC);
    fb.fill_span(0, 20, 30, 0xCCCC);   // entirely right of the buffer
    fb.fill_span(0, -30, -20, 0xCCCC); // entirely left of the buffer
    CHECK(fb.pixel(0, 0) == 0 && fb.pixel(7, 0) == 0 && fb.pixel(0, 3) == 0);

    return TEST_MAIN_RESULT();
}
