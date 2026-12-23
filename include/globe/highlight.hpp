// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// Overlay for a focused country: its rings drawn as a bold line over a finished frame. The caller
// draws it on a copy of the frame that is shown, so clearing the focus needs no re-render.
#pragma once
#include "globe/countries.hpp"
#include "globe/framebuffer.hpp"
#include "globe/projection.hpp"
#include <vector>
namespace globe {
// Draws every ring of country `id` that faces the viewer, about two pixels wide. Segments with an
// end behind the globe are skipped. Returns the number of segments drawn (0 for an unknown id).
std::size_t draw_country_outline(Framebuffer& fb, const Camera& camera, const Countries& countries,
                                 std::uint32_t id, Rgb565 color);
// Working storage for fill_country_dither, kept by the caller so a steady-state compose allocates
// nothing. Every vector only grows (to the largest country and view seen) and is never shrunk, so
// the first fill of a country, or the first fill after a larger one, may allocate; repeating a fill
// no larger than an earlier one does not. Trigger: a ring with more points, a polygon set with more
// points or a scanline with more crossings than before. Bound: a ring's points plus about one arc
// point per 2 degrees of edge, a limb arc of at most 120 points per exit, and the edges crossing
// one scanline. Freed with the object; there is nothing to cancel.
struct HighlightScratch {
    struct Point {
        double x, y;
    };
    std::vector<Vec3> ring;                // the current ring in camera space, arcs included
    std::vector<Point> points;             // every clipped polygon, one after the other
    std::vector<std::size_t> polygon_ends; // end offset in `points` of each polygon
    std::vector<double> crossings;         // x of the edges crossing one scanline
};

// Paints every other pixel (a checkerboard) inside the country in `color`, so the land underneath
// shows through. Rings are clipped to the visible hemisphere along the limb; holes and separate
// islands are handled by an even-odd fill. Returns the pixels painted; a country that would cover
// most of the disc (an unreliable clip) paints nothing and the outline alone marks it. The
// overload with `scratch` reuses its storage across calls; the other one allocates its own each
// time, so a frame path must use the first.
std::size_t fill_country_dither(Framebuffer& fb, const Camera& camera, const Countries& countries,
                                std::uint32_t id, Rgb565 color, HighlightScratch& scratch);
std::size_t fill_country_dither(Framebuffer& fb, const Camera& camera, const Countries& countries,
                                std::uint32_t id, Rgb565 color);
constexpr Rgb565 kCountryHighlight = rgb565(255, 90, 0);
} // namespace globe
