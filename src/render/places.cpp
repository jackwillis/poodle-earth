// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
#include "globe/places.hpp"
#include <algorithm>
#include <cmath>
namespace globe {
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
void paint_dot(Framebuffer& fb, DotPixel dot) {
    for (int row = dot.y - 2; row <= dot.y + 2; ++row)
        fb.fill_span(row, dot.x - 2, dot.x + 2, 0);
    for (int row = dot.y - 1; row <= dot.y + 1; ++row)
        fb.fill_span(row, dot.x - 1, dot.x + 1, 0xffff);
}
// The pointer's rows, counted away from the dot, whose edge is two rows from its centre: the
// edge's tip, then kPointerRows of colour that widen by a pixel a side, then the edge's base.
constexpr int kPointerRows = 6, kPointerGap = 3;
// Up from the dot, or down where the window's top edge would cut the pointer off.
constexpr int pointer_step(int dot_y) {
    return dot_y < kPointerGap + kPointerRows + 1 ? 1 : -1;
}
} // namespace
std::uint8_t PlaceScene::mark_limit(const Camera& camera) const {
    return data_.has_tiers() ? max_place_tier(camera) : kLastPlaceTier;
}
bool PlaceScene::marked(const Camera& camera, std::uint32_t id,
                        std::optional<std::uint32_t> selected) const {
    return id < points_.size() && (id == selected || data_.tier(id) <= mark_limit(camera));
}
void PlaceScene::draw(Framebuffer& fb, const Camera& camera) const {
    const auto limit = mark_limit(camera);
    for (std::uint32_t i = 0; i < points_.size(); ++i)
        if (data_.tier(i) <= limit)
            if (const auto dot = dot_pixel(camera, points_[i], fb.width(), fb.height()))
                paint_dot(fb, *dot);
}
void PlaceScene::draw_selected_dot(Framebuffer& fb, const Camera& camera, std::uint32_t id) const {
    if (id >= points_.size() || marked(camera, id))
        return;
    if (const auto dot = dot_pixel(camera, points_[id], fb.width(), fb.height()))
        paint_dot(fb, *dot);
}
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
    const auto limit = mark_limit(camera);
    for (std::uint32_t i = 0; i < points_.size(); ++i)
        if (data_.tier(i) > limit && i != pointed)
            continue;
        else if (const auto dot = dot_pixel(camera, points_[i], camera.width, camera.height))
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
                                std::uint8_t first_tier, std::uint8_t last_tier,
                                std::optional<std::uint32_t> selected) {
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
        const bool chosen = i == selected;
        const auto tier = places.tier(i);
        if (tier < first_tier || tier > (chosen ? last_tier : limit) ||
            !label_point(camera, all[i].anchor))
            continue;
        auto candidate = all[i];
        if (chosen)
            candidate.priority = kSelectedPlacePriority;
        if (out.size() < kMaxLabelCandidates) {
            out.push_back(candidate);
            continue;
        }
        // Full: `out` becomes a heap with its least preferred entry in front, replaced when this
        // city goes before it.
        if (dropped++ == 0)
            std::make_heap(out.begin(), out.end(), before);
        if (before(candidate, out.front())) {
            std::pop_heap(out.begin(), out.end(), before);
            out.back() = candidate;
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
