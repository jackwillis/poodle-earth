// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// One label placement per view change (#256). The front ends keep their placed labels between
// presentations and redraw them from this record; they place again only when the key changes.
#pragma once
#include "globe/app.hpp"
#include "globe/label_layout.hpp"
#include <cstddef>
#include <cstdint>
#include <optional>
namespace globe {

// What a placement depends on, besides the candidate lists, which are fixed for the run.
// Placement reads the camera and the city-dot boxes derived from it; every accepted camera, size,
// data or style change bumps the generation, so the generation stands for both. It also reads the
// viewport, which name sets are on and the measured fonts. It never reads terrain or overlays, so
// refinement steps, Expose, update events, tooltip clears and overlay changes keep it valid.
struct LabelPlacementKey {
    std::uint64_t generation = 0;
    int width = 0, height = 0;
    bool countries = false, cities = false;
    // The front end's font-role revision: a number it changes whenever a label face changes.
    std::uint32_t fonts = 0;
    bool operator==(const LabelPlacementKey&) const = default;
};

constexpr LabelPlacementKey label_placement_key(const Model& model, bool countries, bool cities,
                                                std::uint32_t fonts) {
    return {model.generation, model.camera.width, model.camera.height, countries, cities, fonts};
}

// The last placement, as counts into the front end's own PlacedLabel storage (laid out in
// placement order: countries, then large cities, then the other cities), and the key it was made
// under. Empty key: nothing placed yet, or the placement was dropped.
struct LabelPlacement {
    std::optional<LabelPlacementKey> key;
    std::size_t countries = 0, large_cities = 0, small_cities = 0;
    bool valid_for(const LabelPlacementKey& k) const { return key && *key == k; }
    void clear() { *this = {}; }
};

// Re-points labels placed from a filtered `batch` at the caller's full candidate list, through
// each candidate's `source`, so they stay drawable after the batch is refilled. Requires that
// `source` is the candidate's index in that full list (Places::label_candidates does this).
inline void rebase_placed_labels(std::span<const LabelCandidate> batch,
                                 std::span<PlacedLabel> placed) {
    for (auto& label : placed)
        label.candidate = label.candidate < batch.size() ? batch[label.candidate].source : 0;
}

// Whether a label's painted box shares a row with the half-open rows [first_row, end_row): a
// pixel copy of those rows covers part of the label, so the label must be drawn again after it.
constexpr bool label_meets_rows(const LabelBox& box, int first_row, int end_row) {
    return first_row < end_row && box.top < box.bottom && box.top < end_row &&
           first_row < box.bottom;
}

} // namespace globe
