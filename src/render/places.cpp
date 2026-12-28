// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
#include "globe/places.hpp"
#include <algorithm>
#include <cmath>
namespace globe {
void PlaceScene::draw(Framebuffer& fb, const Camera& camera) const {
    for (const auto world : points_) {
        const auto v = to_camera_space(camera, world);
        if (v.z < 0)
            continue;
        const auto p = to_screen(camera, v);
        if (p.x < -3 || p.x > fb.width() + 3 || p.y < -3 || p.y > fb.height() + 3)
            continue;
        const auto x = static_cast<int>(std::floor(p.x + 0.5)),
                   y = static_cast<int>(std::floor(p.y + 0.5));
        for (int row = y - 2; row <= y + 2; ++row)
            fb.fill_span(row, x - 2, x + 2, 0);
        for (int row = y - 1; row <= y + 1; ++row)
            fb.fill_span(row, x - 1, x + 1, 0xffff);
    }
}
namespace {
// The centre pixel of the dot for `world`, or nothing when it is behind the globe or off a window
// of this size: the rule `draw` follows.
struct DotPixel {
    int x, y;
};
std::optional<DotPixel> dot_pixel(const Camera& camera, Vec3 world, int width, int height) {
    const auto v = to_camera_space(camera, world);
    if (v.z < 0)
        return std::nullopt;
    const auto p = to_screen(camera, v);
    if (p.x < -3 || p.x > width + 3 || p.y < -3 || p.y > height + 3)
        return std::nullopt;
    return DotPixel{static_cast<int>(std::floor(p.x + 0.5)),
                    static_cast<int>(std::floor(p.y + 0.5))};
}
// The pointer's rows, counted away from the dot, whose edge is two rows from its centre: the
// edge's tip, then kPointerRows of colour that widen by a pixel a side, then the edge's base.
constexpr int kPointerRows = 6, kPointerGap = 3;
// Up from the dot, or down where the window's top edge would cut the pointer off.
constexpr int pointer_step(int dot_y) {
    return dot_y < kPointerGap + kPointerRows + 1 ? 1 : -1;
}
} // namespace
bool PlaceScene::draw_pointer(Framebuffer& fb, const Camera& camera, std::uint32_t id,
                              Rgb565 color) const {
    if (id >= points_.size())
        return false;
    const auto dot = dot_pixel(camera, points_[id], fb.width(), fb.height());
    if (!dot)
        return false;
    for (int k = 0; k <= kPointerRows + 1; ++k) {
        const int row = dot->y + pointer_step(dot->y) * (kPointerGap + k);
        const int half = std::min(k, kPointerRows);
        fb.fill_span(row, dot->x - half, dot->x + half, rgb565(0, 0, 0));
        if (k >= 1 && k <= kPointerRows)
            fb.fill_span(row, dot->x - (k - 1), dot->x + (k - 1), color);
    }
    return true;
}
void PlaceScene::dot_boxes(const Camera& camera, std::vector<PlacedLabel>& out,
                           std::optional<std::uint32_t> pointed) const {
    out.clear();
    for (std::size_t i = 0; i < points_.size(); ++i)
        if (const auto dot = dot_pixel(camera, points_[i], camera.width, camera.height))
            out.push_back({i, 0, 0, {dot->x - 3, dot->y - 3, dot->x + 4, dot->y + 4}});
    if (!pointed || *pointed >= points_.size())
        return;
    if (const auto dot = dot_pixel(camera, points_[*pointed], camera.width, camera.height)) {
        const int near = dot->y + pointer_step(dot->y) * kPointerGap;
        const int far = near + pointer_step(dot->y) * (kPointerRows + 1);
        out.push_back({*pointed,
                       0,
                       0,
                       {dot->x - kPointerRows - 1, std::min(near, far) - 1,
                        dot->x + kPointerRows + 2, std::max(near, far) + 2}});
    }
}
std::uint8_t max_place_tier(const Camera& camera) {
    // Radius as a fraction of the shorter window side: a whole globe is about half, a close view
    // several times that.
    const double side = camera.width < camera.height ? camera.width : camera.height;
    const double zoom = camera.radius_px / side;
    if (zoom < 0.8)
        return 0;
    if (zoom < 1.4)
        return 1;
    if (zoom < 2.6)
        return 2;
    return kLastPlaceTier;
}
std::size_t select_place_labels(const Places& places, std::span<const LabelCandidate> all,
                                const Camera& camera, std::vector<LabelCandidate>& out,
                                std::uint8_t first_tier, std::uint8_t last_tier) {
    out.clear();
    const auto limit = std::min(max_place_tier(camera), last_tier);
    // True when `a` is kept in preference to `b`. A larger depth is nearer the middle of the view.
    const auto before = [&](const LabelCandidate& a, const LabelCandidate& b) {
        if (a.priority != b.priority)
            return a.priority > b.priority;
        const double za = to_camera_space(camera, a.anchor).z;
        const double zb = to_camera_space(camera, b.anchor).z;
        return za != zb ? za > zb : places.qid(a.source) < places.qid(b.source);
    };
    std::size_t dropped = 0;
    for (std::uint32_t i = 0; i < all.size() && i < places.count(); ++i) {
        if (places.tier(i) < first_tier || places.tier(i) > limit ||
            !label_point(camera, all[i].anchor))
            continue;
        if (out.size() < kMaxLabelCandidates) {
            out.push_back(all[i]);
            continue;
        }
        // Full: `out` becomes a heap with its least preferred entry in front, replaced when this
        // city goes before it.
        if (dropped++ == 0)
            std::make_heap(out.begin(), out.end(), before);
        if (before(all[i], out.front())) {
            std::pop_heap(out.begin(), out.end(), before);
            out.back() = all[i];
            std::push_heap(out.begin(), out.end(), before);
        }
    }
    if (dropped != 0) // back to pack order, which is what the placer sees when nothing is dropped
        std::sort(out.begin(), out.end(), [](const LabelCandidate& a, const LabelCandidate& b) {
            return a.source < b.source;
        });
    return dropped;
}
} // namespace globe
