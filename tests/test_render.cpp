// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// Usage: test_render [REPO_ROOT] [--update-golden]
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "atlas_util.hpp"
#include "check.hpp"
#include "globe/projection.hpp"
#include "globe/raster.hpp"
#include "globe/render.hpp"

using namespace globe;
using namespace atlas_util;

namespace {

bool g_update_golden = false;

struct Lcg {
    std::uint32_t state;
    double next() { // [0, 1)
        state = state * 1664525U + 1013904223U;
        return static_cast<double>(state >> 8) / 16777216.0;
    }
};

Framebuffer make_fb(int w, int h) {
    auto fb = Framebuffer::create(w, h);
    CHECK(fb.has_value());
    return std::move(*fb);
}

std::vector<std::pair<int, int>> pixels_set(const Framebuffer& fb, Rgb565 color) {
    std::vector<std::pair<int, int>> out;
    for (int y = 0; y < fb.height(); ++y) {
        for (int x = 0; x < fb.width(); ++x) {
            if (fb.pixel(x, y) == color) {
                out.emplace_back(x, y);
            }
        }
    }
    return out;
}

std::size_t count(const Framebuffer& fb, Rgb565 color) {
    return pixels_set(fb, color).size();
}

constexpr Rgb565 kInk = 0xFFFF;

void test_line_exact_pixels() {
    Framebuffer fb = make_fb(8, 8);
    fb.clear(0);
    draw_line(fb, 0.5, 0.5, 5.5, 2.5, kInk); // pixels (0,0) to (5,2)
    const std::vector<std::pair<int, int>> expected = {{0, 0}, {1, 0}, {2, 1},
                                                       {3, 1}, {4, 2}, {5, 2}};
    // pixels_set scans rows; compare as sets.
    auto got = pixels_set(fb, kInk);
    CHECK(got.size() == expected.size());
    for (const auto& p : expected) {
        CHECK(fb.pixel(p.first, p.second) == kInk);
    }

    fb.clear(0);
    draw_line(fb, 0, 0, 7, 7, kInk);
    for (int i = 0; i < 8; ++i) {
        CHECK(fb.pixel(i, i) == kInk);
    }
    CHECK(count(fb, kInk) == 8);

    fb.clear(0);
    draw_line(fb, 1, 3, 6, 3, kInk); // horizontal
    CHECK(count(fb, kInk) == 6 && fb.pixel(1, 3) == kInk && fb.pixel(6, 3) == kInk);
    fb.clear(0);
    draw_line(fb, 4, 7, 4, 1, kInk); // vertical, upward
    CHECK(count(fb, kInk) == 7 && fb.pixel(4, 1) == kInk && fb.pixel(4, 7) == kInk);
    fb.clear(0);
    draw_line(fb, 3.2, 3.9, 3.7, 3.1, kInk); // both ends in the same pixel
    CHECK(count(fb, kInk) == 1 && fb.pixel(3, 3) == kInk);
    fb.clear(0);
    draw_line(fb, 0.5, 6.5, 2.5, 0.5, kInk); // steep, upward
    CHECK(fb.pixel(0, 6) == kInk && fb.pixel(2, 0) == kInk);
    CHECK(count(fb, kInk) == 7); // one pixel per row
}

void test_line_symmetry_and_connectivity() {
    Lcg rng{5};
    Framebuffer a = make_fb(40, 40);
    Framebuffer b = make_fb(40, 40);
    for (int i = 0; i < 500; ++i) {
        const double x0 = rng.next() * 60.0 - 10.0;
        const double y0 = rng.next() * 60.0 - 10.0;
        const double x1 = rng.next() * 60.0 - 10.0;
        const double y1 = rng.next() * 60.0 - 10.0;
        a.clear(0);
        b.clear(0);
        draw_line(a, x0, y0, x1, y1, kInk);
        draw_line(b, x1, y1, x0, y0, kInk);
        CHECK(std::memcmp(a.data(), b.data(), a.byte_size()) == 0);
    }
    // A line wholly inside has exactly max(|dx|, |dy|) + 1 pixels (one per major step) and every
    // pixel touches the next (8-connected).
    for (int i = 0; i < 300; ++i) {
        const int x0 = static_cast<int>(rng.next() * 40);
        const int y0 = static_cast<int>(rng.next() * 40);
        const int x1 = static_cast<int>(rng.next() * 40);
        const int y1 = static_cast<int>(rng.next() * 40);
        a.clear(0);
        draw_line(a, x0 + 0.5, y0 + 0.5, x1 + 0.5, y1 + 0.5, kInk);
        const int major = std::max(std::abs(x1 - x0), std::abs(y1 - y0));
        CHECK(static_cast<int>(count(a, kInk)) == major + 1);
        CHECK(a.pixel(x0, y0) == kInk && a.pixel(x1, y1) == kInk);
    }
}

// Clipping is exact: drawing into a small buffer equals cropping the same line drawn into a
// larger one.
void test_line_clipping_is_exact() {
    Lcg rng{11};
    const int ox = 70;
    const int oy = 50;
    Framebuffer big = make_fb(200, 200);
    Framebuffer small = make_fb(40, 30);
    for (int i = 0; i < 2000; ++i) {
        const double x0 = rng.next() * 190.0 + 5.0;
        const double y0 = rng.next() * 190.0 + 5.0;
        const double x1 = rng.next() * 190.0 + 5.0;
        const double y1 = rng.next() * 190.0 + 5.0;
        big.clear(0);
        small.clear(0);
        draw_line(big, x0, y0, x1, y1, kInk);
        draw_line(small, x0 - ox, y0 - oy, x1 - ox, y1 - oy, kInk);
        for (int y = 0; y < small.height(); ++y) {
            for (int x = 0; x < small.width(); ++x) {
                if (small.pixel(x, y) != big.pixel(x + ox, y + oy)) {
                    std::printf("mismatch line %d (%f,%f)-(%f,%f) at %d,%d\n", i, x0, y0, x1, y1, x,
                                y);
                    CHECK(false);
                    return;
                }
            }
        }
    }
}

void test_line_integer_boundaries() {
    Framebuffer fb = make_fb(8, 8);
    // Values on either side of zero and integer boundaries: truncation is not floor.
    const double ends[] = {-0.00001, 0.0, 0.99999, 1.0, 1.00001, 6.99999, 7.0};
    for (double start : ends) {
        for (double end : ends) {
            fb.clear(0);
            draw_line(fb, start, 2.5, end, 2.5, kInk);
            const int lo = static_cast<int>(std::floor(std::min(start, end)));
            const int hi = static_cast<int>(std::floor(std::max(start, end)));
            for (int x = 0; x < fb.width(); ++x) {
                CHECK((fb.pixel(x, 2) == kInk) == (x >= lo && x <= hi));
            }
        }
    }
    // Both endpoints outside the safety box must still be clipped; division and conversion
    // remain bounded. Cover each axis and reversed endpoints.
    for (bool reverse : {false, true}) {
        const double a = reverse ? 1e9 : -1e9;
        const double b = -a;
        fb.clear(0);
        draw_line(fb, a, 3.5, b, 3.5, kInk);
        CHECK(count(fb, kInk) == 8);
        fb.clear(0);
        draw_line(fb, 3.5, a, 3.5, b, kInk);
        CHECK(count(fb, kInk) == 8);
    }
}

// Independent oracle: draw_line as it was before the 32-bit walk (#97), all in 64-bit integers.
// Only for input already inside the +-1e6 clip box, which every caller below uses.
void reference_line(Framebuffer& fb, double x0, double y0, double x1, double y1, Rgb565 color) {
    const auto floor64 = [](double v) {
        const auto t = static_cast<std::int64_t>(v);
        return t - (v < static_cast<double>(t) ? 1 : 0);
    };
    std::int64_t ax = floor64(x0), ay = floor64(y0), bx = floor64(x1), by = floor64(y1);
    if (std::max(ay, by) < fb.first_row() || std::min(ay, by) >= fb.end_row()) {
        return;
    }
    const auto walk = [](std::int64_t a0, std::int64_t b0, std::int64_t a1, std::int64_t b1,
                         std::int64_t a_min, std::int64_t a_max, auto plot) {
        const std::int64_t da = a1 - a0, db = b1 - b0;
        const std::int64_t adb = db < 0 ? -db : db, sgn = db < 0 ? -1 : 1;
        const std::int64_t kmin = std::max<std::int64_t>(0, a_min - a0);
        const std::int64_t kmax = std::min<std::int64_t>(da, a_max - a0);
        if (kmin > kmax) {
            return;
        }
        if (da == 0) {
            plot(a0, b0);
            return;
        }
        const std::int64_t num = 2 * adb * kmin + da;
        std::int64_t b = b0 + sgn * (num / (2 * da));
        std::int64_t r = num % (2 * da);
        for (std::int64_t k = kmin; k <= kmax; ++k) {
            plot(a0 + k, b);
            r += 2 * adb;
            if (r >= 2 * da) {
                r -= 2 * da;
                b += sgn;
            }
        }
    };
    const auto plot = [&](std::int64_t x, std::int64_t y) {
        fb.set_pixel(static_cast<int>(x), static_cast<int>(y), color);
    };
    if (std::llabs(bx - ax) >= std::llabs(by - ay)) {
        if (ax > bx) {
            std::swap(ax, bx);
            std::swap(ay, by);
        }
        walk(ax, ay, bx, by, 0, fb.width() - 1, plot);
    } else {
        if (ay > by) {
            std::swap(ax, bx);
            std::swap(ay, by);
        }
        walk(ay, ax, by, bx, fb.first_row(), fb.end_row() - 1,
             [&](std::int64_t y, std::int64_t x) { plot(x, y); });
    }
}

bool line_matches_reference(Framebuffer& a, Framebuffer& b, double x0, double y0, double x1,
                            double y1) {
    a.clear(0);
    b.clear(0);
    draw_line(a, x0, y0, x1, y1, kInk);
    reference_line(b, x0, y0, x1, y1, kInk);
    if (std::memcmp(a.data(), b.data(), a.byte_size()) != 0) {
        std::printf("32-bit walk differs: (%.3f,%.3f)-(%.3f,%.3f)\n", x0, y0, x1, y1);
        return false;
    }
    return true;
}

// The 32-bit walk draws exactly the 64-bit walk's pixels, either side of its 32,767-pixel
// length limit and with the visible part near either end of a long line (a large first step
// is the largest intermediate value).
void test_line_32bit_walk_matches_64bit() {
    Framebuffer a = make_fb(64, 48);
    Framebuffer b = make_fb(64, 48);
    int mismatches = 0;
    for (int len = 32700; len <= 32840; len += (len >= 32760 && len < 32776) ? 1 : 20) {
        const double l = len;
        for (double slope : {0.0, 1.0 / l, 0.25, 0.5, 1.0 - 1.0 / l, 1.0}) {
            const double rise = slope * l;
            // The visible part is at the far end, the middle, then the start of the line.
            for (double offset : {-l + 30.5, -l / 2.0, 10.5}) {
                // x major, then y major, each also reversed.
                mismatches += !line_matches_reference(a, b, offset, 20.5, offset + l, 20.5 - rise);
                mismatches += !line_matches_reference(a, b, offset + l, 20.5 + rise, offset, 20.5);
                mismatches += !line_matches_reference(a, b, 30.5, offset, 30.5 + rise, offset + l);
                mismatches += !line_matches_reference(a, b, 30.5 - rise, offset + l, 30.5, offset);
            }
        }
    }
    Lcg rng{97};
    for (int i = 0; i < 4000; ++i) {
        const double span = i % 2 == 0 ? 120.0 : 160000.0; // short lines and lines past the limit
        const double x0 = rng.next() * span - span / 2 + 32;
        const double y0 = rng.next() * span - span / 2 + 24;
        const double x1 = rng.next() * span - span / 2 + 32;
        const double y1 = rng.next() * span - span / 2 + 24;
        if (i % 3 == 0) {
            a.clip_rows(10, 30);
            b.clip_rows(10, 30);
        } else {
            a.clip_rows(0, a.height());
            b.clip_rows(0, b.height());
        }
        mismatches += !line_matches_reference(a, b, x0, y0, x1, y1);
    }
    CHECK(mismatches == 0);
}

void test_line_extremes() {
    Framebuffer fb = make_fb(16, 8);
    fb.clear(0);
    const double nan = std::nan("");
    const double inf = INFINITY;
    draw_line(fb, nan, 0, 5, 5, kInk);
    draw_line(fb, 0, 0, inf, 5, kInk);
    draw_line(fb, -inf, 0, 5, 5, kInk);
    CHECK(count(fb, kInk) == 0);
    // Absurdly long lines still draw their visible part, in bounded time.
    draw_line(fb, -1e9, 5.5, 1e9, 5.5, kInk);
    CHECK(count(fb, kInk) == 16);
    fb.clear(0);
    draw_line(fb, -1e9, -1e9, 1e9, 1e9, kInk); // diagonal through the origin
    CHECK(fb.pixel(3, 3) == kInk && fb.pixel(0, 0) == kInk && fb.pixel(7, 7) == kInk);
    // Beyond double precision the +-1e6 clip box cannot be resolved; the result is unspecified
    // but must be safe.
    draw_line(fb, 1e300, 1e300, -1e300, -1e300, kInk);
    fb.clear(0);
    draw_line(fb, -50, -50, -10, -10, kInk); // entirely outside
    draw_line(fb, 20, 0, 90, 4, kInk);       // entirely right of the buffer
    CHECK(count(fb, kInk) == 0);
}

void test_fill_disc() {
    Lcg rng{23};
    Framebuffer fb = make_fb(48, 40);
    for (int i = 0; i < 300; ++i) {
        const double cx = rng.next() * 70.0 - 10.0;
        const double cy = rng.next() * 60.0 - 10.0;
        const double r = rng.next() * 30.0 + 0.2;
        fb.clear(0);
        fill_disc(fb, cx, cy, r, kInk);
        for (int y = 0; y < fb.height(); ++y) {
            for (int x = 0; x < fb.width(); ++x) {
                const double dx = x + 0.5 - cx;
                const double dy = y + 0.5 - cy;
                const bool inside = dx * dx + dy * dy <= r * r;
                if ((fb.pixel(x, y) == kInk) != inside) {
                    std::printf("disc mismatch c=(%f,%f) r=%f at %d,%d\n", cx, cy, r, x, y);
                    CHECK(false);
                    return;
                }
            }
        }
    }
    fb.clear(0);
    fill_disc(fb, 24, 20, 1e12, kInk); // covers everything, still fast
    CHECK(count(fb, kInk) == 48U * 40U);
    fb.clear(0);
    fill_disc(fb, 24, 20, 0.0, kInk);
    fill_disc(fb, 24, 20, -3.0, kInk);
    fill_disc(fb, std::nan(""), 20, 5.0, kInk);
    fill_disc(fb, 24, 20, INFINITY, kInk);
    CHECK(count(fb, kInk) == 0);
}

// ---- globe rendering ------------------------------------------------------------------

constexpr Palette kTestPalette = {
    0x0000, // background
    0x001F, // ocean (blue)
    0x07E0, // graticule (green)
    0xFFE0, // coastline (yellow)
    0xF800, // border (red)
};

char glyph(Rgb565 c) {
    if (c == kTestPalette.background)
        return '.';
    if (c == kTestPalette.ocean)
        return '~';
    if (c == kTestPalette.graticule)
        return '+';
    if (c == kTestPalette.coastline)
        return '#';
    if (c == kTestPalette.border)
        return 'x';
    return '?';
}

std::string ascii(const Framebuffer& fb) {
    std::string out;
    for (int y = 0; y < fb.height(); ++y) {
        for (int x = 0; x < fb.width(); ++x) {
            out += glyph(fb.pixel(x, y));
        }
        out += '\n';
    }
    return out;
}

std::uint16_t lon_q(double lon) {
    return static_cast<std::uint16_t>((lon + 180.0) / 360.0 * 65536.0);
}
std::uint16_t lat_q(double lat) {
    return static_cast<std::uint16_t>((lat + 90.0) / 360.0 * 65536.0);
}
double lon_q_to_deg(std::uint16_t q) {
    return q * (360.0 / 65536.0) - 180.0;
}
double lat_q_to_deg(std::uint16_t q) {
    return q * (360.0 / 65536.0) - 90.0;
}

// A hand-made world: the equator from -150 to 150 (coast), the lon 0 meridian from -80 to 80
// (border), and a small coastline on the far side at lon 180 (hidden when facing lon 0).
Bytes synthetic_atlas() {
    Poly equator{1, {}};
    for (int lon = -150; lon <= 150; lon += 30)
        equator.points.emplace_back(lon_q(lon), lat_q(0));
    Poly meridian{2, {}};
    for (int lat = -80; lat <= 80; lat += 20)
        meridian.points.emplace_back(lon_q(0), lat_q(lat));
    Poly rear{1, {{0, lat_q(0)}, {0, lat_q(20)}, {0, lat_q(40)}}};
    return make_atlas({equator, meridian, rear}, "synthetic");
}

Atlas parse_or_die(const Bytes& b) {
    auto a = Atlas::parse(b.data(), b.size());
    CHECK(a.has_value());
    if (!a) {
        std::abort();
    }
    return *a;
}

Camera cam(double lat, double lon, double heading, double radius, int w, int h) {
    auto c = make_camera({{lat, lon}, heading, radius, w, h});
    CHECK(c.has_value());
    return c.value_or(Camera{});
}

void check_golden(const std::string& root, const char* name, const Framebuffer& fb) {
    const std::string path = root + "/tests/golden/" + name + ".txt";
    const std::string got = ascii(fb);
    if (g_update_golden) {
        std::FILE* f = std::fopen(path.c_str(), "wb");
        CHECK(f != nullptr);
        if (f) {
            std::fwrite(got.data(), 1, got.size(), f);
            std::fclose(f);
        }
        return;
    }
    std::FILE* f = std::fopen(path.c_str(), "rb");
    CHECK(f != nullptr);
    if (!f) {
        return;
    }
    std::string want;
    char buf[1024];
    std::size_t n = 0;
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0)
        want.append(buf, n);
    std::fclose(f);
    if (want != got) {
        std::printf("golden frame %s differs.\n--- want\n%s--- got\n%s", name, want.c_str(),
                    got.c_str());
    }
    CHECK(want == got);
}

void test_golden_frames(const std::string& root) {
    const Bytes bytes = synthetic_atlas();
    const Atlas atlas = parse_or_die(bytes);
    Framebuffer fb = make_fb(48, 36);
    render_globe(fb, cam(0, 0, 0, 16, 48, 36), atlas, kTestPalette, Layers{});
    check_golden(root, "front", fb);
    Framebuffer fb2 = make_fb(40, 40);
    render_globe(fb2, cam(60, 120, 30, 14, 40, 40), atlas, kTestPalette, Layers{});
    check_golden(root, "oblique", fb2);
}

void test_render_properties() {
    const Bytes bytes = synthetic_atlas();
    const Atlas atlas = parse_or_die(bytes);
    Framebuffer fb = make_fb(96, 72);

    // Nothing is drawn outside the globe's disc (one pixel of rounding allowance).
    const Camera front = cam(0, 0, 0, 30, 96, 72);
    render_globe(fb, front, atlas, kTestPalette, Layers{});
    for (int y = 0; y < fb.height(); ++y) {
        for (int x = 0; x < fb.width(); ++x) {
            const double d = std::hypot(x + 0.5 - front.center_x, y + 0.5 - front.center_y);
            if (d > front.radius_px + 1.5) {
                CHECK(fb.pixel(x, y) == kTestPalette.background);
            }
        }
    }
    CHECK(count(fb, kTestPalette.ocean) > 0);
    CHECK(count(fb, kTestPalette.coastline) > 0);
    CHECK(count(fb, kTestPalette.border) > 0);
    CHECK(count(fb, kTestPalette.graticule) > 0);

    // Layer switches.
    render_globe(fb, front, atlas, kTestPalette, Layers{false, true, true});
    CHECK(count(fb, kTestPalette.graticule) == 0 && count(fb, kTestPalette.coastline) > 0);
    render_globe(fb, front, atlas, kTestPalette, Layers{true, false, true});
    CHECK(count(fb, kTestPalette.coastline) == 0 && count(fb, kTestPalette.border) > 0);
    render_globe(fb, front, atlas, kTestPalette, Layers{true, true, false});
    CHECK(count(fb, kTestPalette.border) == 0 && count(fb, kTestPalette.coastline) > 0);
    render_globe(fb, front, atlas, kTestPalette, Layers{false, false, false});
    CHECK(count(fb, kTestPalette.ocean) > 0 && count(fb, kTestPalette.coastline) == 0 &&
          count(fb, kTestPalette.border) == 0 && count(fb, kTestPalette.graticule) == 0);

    // The far-side feature (lon 180, lat 0..40) appears only when that side faces the camera;
    // with only coastlines on and the front view, the coast pixels are the equator alone, so
    // nothing lies above the equator line.
    render_globe(fb, front, atlas, kTestPalette, Layers{false, true, false});
    for (int y = 0; y < fb.height(); ++y) {
        for (int x = 0; x < fb.width(); ++x) {
            if (fb.pixel(x, y) == kTestPalette.coastline) {
                CHECK(std::abs(y - 36) <= 1);
            }
        }
    }
    const Camera back = cam(20, 180, 0, 30, 96, 72);
    render_globe(fb, back, atlas, kTestPalette, Layers{false, true, false});
    bool above_equator = false;
    for (int y = 0; y < 34; ++y) {
        for (int x = 0; x < fb.width(); ++x) {
            above_equator |= fb.pixel(x, y) == kTestPalette.coastline;
        }
    }
    CHECK(above_equator);

    // Determinism: same inputs, same bytes.
    Framebuffer a = make_fb(96, 72);
    Framebuffer b = make_fb(96, 72);
    const RenderStats sa = render_globe(a, front, atlas, kTestPalette, Layers{});
    const RenderStats sb = render_globe(b, front, atlas, kTestPalette, Layers{});
    CHECK(std::memcmp(a.data(), b.data(), a.byte_size()) == 0);
    CHECK(sa.segments == sb.segments && sa.lines_drawn == sb.lines_drawn);
    CHECK(sa.segments_visible > 0 && sa.segments_visible < sa.segments);
}

// Long arcs are drawn as short straight pieces through points of the chord, normalized onto the
// sphere. The result must stay on the true great circle to within a pixel or two, whatever the
// arc length, including arcs long enough to use the exact (slow) normalization.
void test_long_arcs_follow_the_great_circle() {
    struct Case {
        double lat0, lon0, lat1, lon1;
    };
    const Case cases[] = {
        {0, -5, 0, 5},      // short: one straight piece
        {10, -30, 25, 20},  // about 50 degrees
        {50, -70, -40, 60}, // oblique, well over 100 degrees
        {35, -80, -35, 80}, // about 165 degrees: the exact (slow) normalization path
        {80, -170, 80, 10}, // over the pole
    };
    for (const Case& k : cases) {
        const double radii[] = {60.0, 300.0};
        for (const double radius : radii) {
            Poly line{1, {{lon_q(k.lon0), lat_q(k.lat0)}, {lon_q(k.lon1), lat_q(k.lat1)}}};
            const Bytes bytes = make_atlas({line}, "arc");
            const Atlas atlas = parse_or_die(bytes);
            // Center the view on the arc's midpoint so it is on screen at every zoom.
            const Vec3 a =
                to_unit_vector({lat_q_to_deg(lat_q(k.lat0)), lon_q_to_deg(lon_q(k.lon0))});
            const Vec3 b =
                to_unit_vector({lat_q_to_deg(lat_q(k.lat1)), lon_q_to_deg(lon_q(k.lon1))});
            const LatLon mid = from_unit_vector(normalized(a + b));
            // An arc through the view center projects to a straight line, where point spacing
            // cannot show. At low zoom, tilt the camera so the arc projects to a true curve;
            // zoomed in, stay centered so the arc is still on screen.
            const double tilt = radius <= 100.0 ? 25.0 : 0.0;
            const Camera c = cam(mid.lat_deg + tilt, mid.lon_deg, 0, radius, 160, 160);
            Framebuffer actual = make_fb(160, 160);
            render_globe(actual, c, atlas, kTestPalette, Layers{false, true, false});

            // Expected: the exact great-circle arc, sampled far more finely than any pixel.
            Framebuffer expected = make_fb(160, 160);
            expected.clear(0);
            Vec3 pts[1601];
            const std::size_t n =
                subdivide_arc(a, b, angle_between(a, b) / 1600.0 * 1.0001, pts, 1601);
            CHECK(n > 100);
            bool have_prev = false;
            ScreenPoint prev{0, 0};
            for (std::size_t i = 0; i < n; ++i) {
                const Vec3 v = to_camera_space(c, pts[i]);
                if (!is_front(v)) {
                    have_prev = false;
                    continue;
                }
                const ScreenPoint p = to_screen(c, v);
                if (have_prev) {
                    draw_line(expected, prev.x, prev.y, p.x, p.y, kInk);
                }
                prev = p;
                have_prev = true;
            }
            const auto want = pixels_set(expected, kInk);
            const auto got = pixels_set(actual, kTestPalette.coastline);
            // Compare symmetrically, ignoring the last pixel of each end (clipping at the horizon
            // may end the two on slightly different pixels).
            const auto near_any = [](const std::vector<std::pair<int, int>>& set, int x, int y) {
                for (const auto& q : set) {
                    const int dx = q.first - x;
                    const int dy = q.second - y;
                    if (dx * dx + dy * dy <= 2 * 2) {
                        return true;
                    }
                }
                return false;
            };
            int far_got = 0;
            for (const auto& q : got) {
                far_got += near_any(want, q.first, q.second) ? 0 : 1;
            }
            int far_want = 0;
            for (const auto& q : want) {
                far_want += near_any(got, q.first, q.second) ? 0 : 1;
            }
            if (far_got > 2 || far_want > 2 || got.empty()) {
                std::printf("arc (%g,%g)->(%g,%g) r=%g: %d drawn pixels and %d exact pixels are "
                            "more than 2px away (%zu vs %zu)\n",
                            k.lat0, k.lon0, k.lat1, k.lon1, radius, far_got, far_want, got.size(),
                            want.size());
            }
            CHECK(!got.empty());
            CHECK(far_got <= 2 && far_want <= 2);
        }
    }
}

// The Scene (cached vertex vectors) must draw exactly what the reference path draws.
void test_scene_matches_reference(const std::string& root) {
    // Synthetic atlas first: golden scenes, all layer combinations.
    {
        const Bytes bytes = synthetic_atlas();
        const Atlas atlas = parse_or_die(bytes);
        const auto scene = Scene::create(atlas);
        CHECK(scene.has_value());
        if (!scene) {
            return;
        }
        CHECK(scene->bytes() > 0);
        Framebuffer a = make_fb(64, 48);
        Framebuffer b = make_fb(64, 48);
        for (int mask = 0; mask < 8; ++mask) {
            const Layers layers{(mask & 1) != 0, (mask & 2) != 0, (mask & 4) != 0};
            const Camera c = cam(30, 40, 20, 22, 64, 48);
            const RenderStats sa = render_globe(a, c, atlas, kTestPalette, layers);
            const RenderStats sb = render_globe(b, c, *scene, kTestPalette, layers);
            CHECK(std::memcmp(a.data(), b.data(), a.byte_size()) == 0);
            CHECK(sb.segments <= sa.segments && sa.segments_visible == sb.segments_visible &&
                  sa.lines_drawn == sb.lines_drawn);
        }
    }
    // The real atlas, many random cameras, including extreme zoom.
    std::FILE* f = std::fopen((root + "/data/atlas.gatl").c_str(), "rb");
    CHECK(f != nullptr);
    if (!f) {
        return;
    }
    Bytes bytes;
    std::uint8_t buf[4096];
    std::size_t n = 0;
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0)
        bytes.insert(bytes.end(), buf, buf + n);
    std::fclose(f);
    const Atlas atlas = parse_or_die(bytes);
    const auto scene = Scene::create(atlas);
    CHECK(scene.has_value());
    if (!scene) {
        return;
    }
    // Atlas vertices plus 605 parallel and 732 meridian samples, 24 bytes each.
    CHECK(scene->bytes() ==
          (8120U + 605U + 732U) * sizeof(Vec3) + atlas.polyline_count() * sizeof(PolylineCap));
    Framebuffer a = make_fb(80, 60);
    Framebuffer b = make_fb(80, 60);
    Framebuffer unculled = make_fb(80, 60);
    std::uint32_t culled = 0;
    Lcg rng{2024};
    const double radii[] = {3.0, 24.0, 40.0, 300.0, 5000.0};
    for (int i = 0; i < 40; ++i) {
        const Camera c = cam(rng.next() * 170 - 85, rng.next() * 360 - 180, rng.next() * 360,
                             radii[i % 5], 80, 60);
        render_globe(a, c, atlas, kDefaultPalette, Layers{});
        const auto stats = render_globe(b, c, *scene, kDefaultPalette, Layers{});
        culled += stats.polylines_culled;
        const auto plain = render_globe(unculled, c, *scene, kDefaultPalette, Layers{}, false);
        CHECK(plain.polylines_culled == 0);
        CHECK(stats.segments_visible == plain.segments_visible);
        CHECK(stats.lines_drawn == plain.lines_drawn);
        CHECK(std::memcmp(b.data(), unculled.data(), b.byte_size()) == 0);
        if (std::memcmp(a.data(), b.data(), a.byte_size()) != 0) {
            std::printf("scene path differs from reference at camera %d\n", i);
            CHECK(false);
            break;
        }
    }
    CHECK(culled > 0); // this must exercise culling, not merely compare two unculled paths
}

void test_refinement_bands() {
    const auto bytes = synthetic_atlas();
    const auto atlas = parse_or_die(bytes);
    const auto scene = Scene::create(atlas);
    CHECK(scene.has_value());
    if (!scene)
        return;
    auto expected = make_fb(80, 61);
    auto actual = make_fb(80, 61);
    const auto camera = cam(20, 40, 30, 25, 80, 61);
    RenderQuality quality{1.5, false};
    render_globe(expected, camera, *scene, kTestPalette, Layers{}, true, quality);
    actual.clear(0xAAAA);
    RefinementJob job(camera, *scene, kTestPalette, Layers{}, quality, 7);
    unsigned steps = 0;
    while (job.active() && steps < 10000) {
        const std::vector<Rgb565> previous(actual.data(), actual.data() + 80 * 61);
        const auto result = job.step(actual, 7, 7);
        CHECK(actual.first_row() == 0 && actual.end_row() == 61);
        for (int y = 0; y < 61; ++y) {
            if (y < result.first_row || y >= result.end_row) {
                CHECK(std::memcmp(actual.data() + y * 80, previous.data() + y * 80,
                                  80 * sizeof(Rgb565)) == 0);
            }
        }
        CHECK(result.work_units <= 7);
        CHECK(result.first_row >= 0 && result.end_row <= 61);
        CHECK(result.end_row - result.first_row <= kRefineBandRows);
        ++steps;
    }
    CHECK(!job.active() && steps > 1 && steps < 10000);
    CHECK(std::memcmp(actual.data(), expected.data(), actual.byte_size()) == 0);
    // A superseded job must not touch even a single pixel, including after partial work.
    RefinementJob cancelled(camera, *scene, kTestPalette, Layers{}, quality, 8);
    cancelled.step(actual, 8, 5);
    std::vector<Rgb565> before(actual.data(), actual.data() + 80 * 61);
    const auto result = cancelled.step(actual, 9, 100);
    CHECK(!cancelled.active() && result.work_units == 0);
    CHECK(std::memcmp(before.data(), actual.data(), actual.byte_size()) == 0);
    RefinementJob zero(camera, *scene, kTestPalette, Layers{}, quality, 10);
    CHECK(zero.step(actual, 10, 0).work_units == 0 && zero.active());
}

// The refinement job redraws a band at a time, but must not re-walk every arc for every band:
// over the whole frame each visible arc is drawn about once, and the pixels still equal the
// single-pass renderer exactly. Cameras include high zoom, where arcs are long and bulge.
void test_refinement_draws_each_arc_once(const std::string& root) {
    std::FILE* f = std::fopen((root + "/data/atlas.gatl").c_str(), "rb");
    CHECK(f != nullptr);
    if (!f) {
        return;
    }
    Bytes bytes;
    std::uint8_t buf[4096];
    std::size_t n = 0;
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0)
        bytes.insert(bytes.end(), buf, buf + n);
    std::fclose(f);
    const Atlas atlas = parse_or_die(bytes);
    const auto scene = Scene::create(atlas);
    CHECK(scene.has_value());
    if (!scene)
        return;
    Lcg rng{2026};
    const double radii[] = {60.0, 110.0, 400.0, 1500.0};
    std::uint64_t job_segments = 0, single_segments = 0;
    std::uint64_t skipped = 0, polylines_skipped = 0;
    for (int i = 0; i < 24; ++i) {
        const int w = 200, h = 150;
        const Camera c = cam(rng.next() * 160 - 80, rng.next() * 360 - 180, rng.next() * 360,
                             radii[i % 4], w, h);
        auto expected = make_fb(w, h);
        auto actual = make_fb(w, h);
        const RenderQuality quality{1.5, false};
        const auto single =
            render_globe(expected, c, *scene, kDefaultPalette, Layers{}, true, quality);
        actual.clear(0x5555);
        RefinementJob job(c, *scene, kDefaultPalette, Layers{}, quality, 1);
        while (job.active())
            job.step(actual, 1);
        CHECK(std::memcmp(actual.data(), expected.data(), actual.byte_size()) == 0);
        job_segments += job.stats().segments;
        single_segments += single.segments;
        skipped += job.stats().segments_skipped;
        polylines_skipped += job.stats().polylines_skipped;
    }
    // Before the fix every one of the ~10 bands re-walked all segments (ratio near the band
    // count); now an arc is considered only by the bands it can touch.
    CHECK(skipped > 0);
    CHECK(polylines_skipped > 0);
    CHECK(job_segments * 10 <= single_segments * 25);
}

// Long arcs bulge away from their chord, so an arc whose endpoints both lie outside a band can
// still cross it. Two-point polylines spanning 100 to 160 degrees put the band edges where the
// bulge matters; every frame must still equal the single-pass render exactly.
void test_refinement_long_arc_bulge() {
    std::vector<Poly> polys;
    const int spans[] = {100, 130, 160};
    for (int lat = -70; lat <= 70; lat += 35) {
        for (int span : spans) {
            for (int start = -180; start < 180; start += 90) {
                int lon0 = start;
                int lon1 = start + span;
                if (lon1 > 180)
                    lon1 -= 360;
                polys.push_back(Poly{1, {{lon_q(lon0), lat_q(lat)}, {lon_q(lon1), lat_q(lat)}}});
            }
        }
    }
    const Bytes bytes = make_atlas(polys, "long arcs");
    const Atlas atlas = parse_or_die(bytes);
    const auto scene = Scene::create(atlas);
    CHECK(scene.has_value());
    if (!scene)
        return;
    Lcg rng{99};
    unsigned skipped = 0;
    for (int i = 0; i < 300; ++i) {
        const int w = 120, h = 70 + static_cast<int>(rng.next() * 60);
        const Camera c = cam(rng.next() * 170 - 85, rng.next() * 360 - 180, rng.next() * 360,
                             30.0 + rng.next() * 200.0, w, h);
        auto expected = make_fb(w, h);
        auto actual = make_fb(w, h);
        const RenderQuality quality{1.5, false};
        render_globe(expected, c, *scene, kDefaultPalette, Layers{false, true, true}, true,
                     quality);
        actual.clear(0x3333);
        RefinementJob job(c, *scene, kDefaultPalette, Layers{false, true, true}, quality, 1);
        while (job.active())
            job.step(actual, 1);
        if (std::memcmp(actual.data(), expected.data(), actual.byte_size()) != 0) {
            std::printf("refinement differs from single pass at camera %d\n", i);
            CHECK(false);
            break;
        }
        skipped += job.stats().segments_skipped;
    }
    CHECK(skipped > 100);
}

void test_extreme_cameras(const std::string& root) {
    // Many random and extreme cameras over the real atlas: no crash, no sanitizer finding.
    std::FILE* f = std::fopen((root + "/data/atlas.gatl").c_str(), "rb");
    CHECK(f != nullptr);
    if (!f) {
        return;
    }
    Bytes bytes;
    std::uint8_t buf[4096];
    std::size_t n = 0;
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0)
        bytes.insert(bytes.end(), buf, buf + n);
    std::fclose(f);
    const Atlas atlas = parse_or_die(bytes);

    Framebuffer fb = make_fb(64, 48);
    Lcg rng{77};
    const double radii[] = {1e-3, 0.5, 5.0, 24.0, 300.0, 1e4};
    for (int i = 0; i < 48; ++i) {
        const Camera c = cam(rng.next() * 180 - 90, rng.next() * 720 - 360, rng.next() * 360,
                             radii[i % 6], 64, 48);
        render_globe(fb, c, atlas, kDefaultPalette, Layers{});
    }
    // Absurd zoom: each segment hits the subdivision cap; once is enough to prove it is safe.
    render_globe(fb, cam(10, 20, 0, 1e6, 64, 48), atlas, kDefaultPalette, Layers{});
    render_globe(fb, cam(-80, 170, 45, 1e9, 64, 48), atlas, kDefaultPalette, Layers{});

    // A normal view: every atlas segment (7653) and graticule segment (1320) is considered.
    const Camera normal = cam(20, 10, 0, 22, 64, 48);
    const RenderStats s = render_globe(fb, normal, atlas, kDefaultPalette, Layers{});
    CHECK(s.segments == 7653U + 1320U);
    CHECK(s.segments_visible > 2000 && s.segments_visible < 7000);
    CHECK(s.lines_drawn >= s.segments_visible);
    CHECK(count(fb, kDefaultPalette.coastline) > 50);
    CHECK(count(fb, kDefaultPalette.border) > 20);
}

} // namespace

int main(int argc, char** argv) {
    std::string root = ".";
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--update-golden") == 0) {
            g_update_golden = true;
        } else {
            root = argv[i];
        }
    }
    test_line_exact_pixels();
    test_line_symmetry_and_connectivity();
    test_line_clipping_is_exact();
    test_line_integer_boundaries();
    test_line_32bit_walk_matches_64bit();
    test_line_extremes();
    test_fill_disc();
    test_golden_frames(root);
    test_render_properties();
    test_long_arcs_follow_the_great_circle();
    test_scene_matches_reference(root);
    test_refinement_bands();
    test_refinement_draws_each_arc_once(root);
    test_refinement_long_arc_bulge();
    test_extreme_cameras(root);
    return TEST_MAIN_RESULT();
}
