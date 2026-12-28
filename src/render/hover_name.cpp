// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
#include "globe/hover_name.hpp"

#include <algorithm>
#include <cmath>

namespace globe {

bool HoverDwell::rest(ScreenPoint at, std::uint64_t now_ms) {
    if (state_ != State::idle && std::fabs(at.x - at_.x) <= kHoverJitterPx &&
        std::fabs(at.y - at_.y) <= kHoverJitterPx)
        return false;
    state_ = State::waiting;
    at_ = at;
    start_ms_ = now_ms;
    return true;
}
bool HoverDwell::ready(std::uint64_t now_ms) const {
    return state_ == State::waiting && now_ms >= start_ms_ + kHoverDwellMs;
}
std::optional<std::uint64_t> HoverDwell::due_ms() const {
    if (state_ != State::waiting)
        return std::nullopt;
    return start_ms_ + kHoverDwellMs;
}

void note_drawn_cities(std::span<const LabelCandidate> candidates,
                       std::span<const PlacedLabel> placed, std::vector<std::uint32_t>& drawn) {
    for (const auto& label : placed)
        if (label.candidate < candidates.size())
            drawn.push_back(candidates[label.candidate].source);
}

std::optional<std::uint32_t> hover_city(const Overlays& overlays, const Camera& camera,
                                        ScreenPoint pointer, std::span<const std::uint32_t> drawn,
                                        const Selection& selection, bool measuring) {
    const auto city = overlays.place_at(camera, pointer, selection, measuring);
    if (!city || std::find(drawn.begin(), drawn.end(), *city) != drawn.end())
        return std::nullopt;
    return city;
}

} // namespace globe
