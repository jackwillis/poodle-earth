// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
#include "check.hpp"
#include "globe/measure.hpp"
#include <cmath>
#include <vector>
using namespace globe;
static bool near(double a, double b, double tolerance) {
    return std::fabs(a - b) <= tolerance;
}
int main() {
    // Known city pairs (great-circle, mean radius).
    const LatLon london{51.5074, -0.1278}, new_york{40.7128, -74.0060};
    const LatLon paris{48.8566, 2.3522}, tokyo{35.6762, 139.6503};
    CHECK(near(great_circle_km(london, new_york), 5570.0, 20.0));
    CHECK(near(great_circle_km(paris, tokyo), 9712.0, 25.0));
    CHECK(
        near(great_circle_km({0, 0}, {0, 180}), 20015.1, 1.0)); // antipodal: half the circumference
    CHECK(near(great_circle_km({90, 0}, {0, 77}), 10007.5, 1.0)); // pole to equator
    CHECK(great_circle_km(london, london) == 0.0);
    CHECK(near(great_circle_km(london, new_york), great_circle_km(new_york, london), 1e-9));
    CHECK(near(great_circle_km({0, 179}, {0, -179}), great_circle_km({0, 0}, {0, 2}),
               1e-6)); // dateline
    // Bearings.
    CHECK(near(initial_bearing_deg({0, 0}, {10, 0}), 0.0, 1e-9));
    CHECK(near(initial_bearing_deg({0, 0}, {0, 90}), 90.0, 1e-9));
    CHECK(near(initial_bearing_deg({0, 0}, {-10, 0}), 180.0, 1e-9));
    CHECK(near(initial_bearing_deg({0, 0}, {0, -90}), 270.0, 1e-9));
    CHECK(near(initial_bearing_deg(london, new_york), 288.0, 1.0)); // about WNW
    CHECK(initial_bearing_deg(london, london) == 0.0);
    // Just west of north: the tiny negative angle must not round up to 360 itself.
    for (const double west : {1e-15, 1e-17, 1e-20, 1e-30}) {
        const double bearing = initial_bearing_deg({0, 0}, {1, -west});
        CHECK(bearing >= 0.0 && bearing < 360.0);
    }
    // The same point given twice has bearing 0 everywhere, not 180 from a rounding residue (#387).
    // Before the fix, a build with -mfma failed this at london and at many grid points.
    int same_point_misses = 0;
    for (double lat = -89.5; lat < 90.0; lat += 7.3)
        for (double lon = -179.5; lon < 180.0; lon += 11.9)
            same_point_misses += initial_bearing_deg({lat, lon}, {lat, lon}) != 0.0;
    CHECK(same_point_misses == 0);
    // The rewritten formula gives the same bearings as the textbook one, evaluated independently in
    // long double, for well-separated points.
    int reference_misses = 0;
    for (int i = 0; i < 2000; ++i) {
        const double lat1 = -80.0 + 160.0 * ((i * 37) % 997) / 997.0;
        const double lon1 = -180.0 + 360.0 * ((i * 53) % 991) / 991.0;
        const double lat2 = -80.0 + 160.0 * ((i * 71) % 983) / 983.0;
        const double lon2 = -180.0 + 360.0 * ((i * 89) % 977) / 977.0;
        if (great_circle_km({lat1, lon1}, {lat2, lon2}) < 1.0)
            continue;
        const long double k = 3.14159265358979323846264338327950288L / 180.0L;
        const long double q1 = lat1 * k, q2 = lat2 * k, dq = (lon2 - lon1) * k;
        const long double ry = std::sin(dq) * std::cos(q2);
        const long double rx =
            std::cos(q1) * std::sin(q2) - std::sin(q1) * std::cos(q2) * std::cos(dq);
        long double reference = std::atan2(ry, rx) / k;
        if (reference < 0)
            reference += 360.0L;
        double difference = std::fabs(initial_bearing_deg({lat1, lon1}, {lat2, lon2}) -
                                      static_cast<double>(reference));
        difference = std::fmin(difference, 360.0 - difference);
        reference_misses += difference > 1e-9;
    }
    CHECK(reference_misses == 0);

    // Overlay: the arc between two points on the visible side draws pixels and marks both ends.
    auto fb = Framebuffer::create(160, 120);
    CHECK(fb);
    if (!fb)
        return 1;
    const auto camera = *make_camera({{0, 0}, 0, 50, 160, 120});
    fb->clear(0);
    const auto drawn = draw_measure(*fb, camera, {0, -30}, {0, 30}, kMeasureColor);
    CHECK(drawn >= 90);
    std::size_t colored = 0;
    for (int i = 0; i < 160 * 120; ++i)
        colored += fb->data()[i] == kMeasureColor;
    CHECK(colored > 100);
    CHECK(fb->pixel(80, 60) == kMeasureColor); // the equator arc passes through the center
    // Points behind the globe draw nothing; antipodes have no unique arc but still mark ends.
    fb->clear(0);
    CHECK(draw_measure(*fb, camera, {0, 150}, {10, 170}, kMeasureColor) == 0);
    for (int i = 0; i < 160 * 120; ++i)
        CHECK(fb->data()[i] == 0);
    CHECK(draw_measure(*fb, camera, {0, 0}, {0, 180}, kMeasureColor) == 0);
    return TEST_MAIN_RESULT();
}
