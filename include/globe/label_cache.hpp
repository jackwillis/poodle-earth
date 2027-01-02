// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// One label placement per view change (#256). The front ends keep their placed labels between
// presentations and redraw them from this record; they place again only when the key changes.
#pragma once
#include "globe/app.hpp"
#include "globe/label_layout.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
namespace globe {

// What a placement depends on, besides the candidate lists, which are fixed for the run.
// Placement reads the camera and the city-dot boxes derived from it; every accepted camera, size,
// data or style change bumps the generation, so the generation stands for both. It also reads the
// viewport, which name sets are on, the measured fonts and which city is pointed at (#394), whose
// pointer country names keep clear of. It never reads terrain or the other overlays, so refinement
// steps, Expose, update events, tooltip clears and overlay changes keep it valid.
struct LabelPlacementKey {
    std::uint64_t generation = 0;
    int width = 0, height = 0;
    bool countries = false, cities = false;
    // The front end's font-role revision: a number it changes whenever a label face changes.
    std::uint32_t fonts = 0;
    std::optional<std::uint32_t> pointed; // the selected city
    bool operator==(const LabelPlacementKey&) const = default;
};

constexpr LabelPlacementKey label_placement_key(const Model& model, bool countries, bool cities,
                                                std::uint32_t fonts) {
    return {model.generation,
            model.camera.width,
            model.camera.height,
            countries,
            cities,
            fonts,
            selected_place(model.selection)};
}

// The last placement, as counts into the front end's own PlacedLabel storage (laid out in
// placement order: countries, then large cities, then the other cities), and the key it was made
// under. Empty key: nothing placed yet, or the placement was dropped.
struct LabelPlacement {
    std::optional<LabelPlacementKey> key;
    std::size_t countries = 0, large_cities = 0, small_cities = 0;
    bool valid_for(const LabelPlacementKey& k) const { return key && *key == k; }
    // Whether these names may stay up as they are over a redraw of the same view: there are some,
    // none is of a kind the reader has turned off, and the fonts are the ones they were placed in.
    bool still_wanted(bool country_names, bool city_names, std::uint32_t fonts) const {
        return key && countries + large_cities + small_cities != 0 && key->fonts == fonts &&
               (countries == 0 || country_names) &&
               (large_cities + small_cities == 0 || city_names);
    }
    void clear() { *this = {}; }
};

// The candidate indexes of the country names in the last placement, written to `out` for
// place_labels' `first`, so a held drag keeps the names its previous frame showed (#346). Country
// names come first in the placed storage and index the fixed country list, so the indexes stay
// valid across frames. Nothing when nothing was placed. Returns how many were written.
inline std::size_t previous_country_candidates(const LabelPlacement& placement,
                                               std::span<const PlacedLabel> placed,
                                               std::span<std::size_t> out) {
    if (!placement.key)
        return 0;
    const std::size_t count = std::min({placement.countries, placed.size(), out.size()});
    for (std::size_t i = 0; i < count; ++i)
        out[i] = placed[i].candidate;
    return count;
}

// The longest form each country's name may take in the next placement, by country index (#342). A
// settled view and the first frame of a drag start with no limit. In a held drag a name placed in
// the last frame keeps to that form or a shorter one, so it cannot switch back and forth. `limits`
// has one entry for each country; the placement is the last one, not yet cleared.
inline void hold_name_forms(bool dragging, bool was_dragging, const LabelPlacement& placement,
                            std::span<const PlacedLabel> placed, std::span<std::uint8_t> limits) {
    if (!dragging || !was_dragging)
        std::fill(limits.begin(), limits.end(), std::uint8_t{0});
    if (!dragging || !placement.key)
        return;
    const std::size_t count = std::min(placement.countries, placed.size());
    for (const auto& label : placed.first(count))
        if (label.candidate < limits.size())
            limits[label.candidate] = label.form;
}

// Whether two keys differ only by camera generation: the same pane, name sets, fonts and city.
constexpr bool same_label_inputs(const LabelPlacementKey& a, const LabelPlacementKey& b) {
    return a.width == b.width && a.height == b.height && a.countries == b.countries &&
           a.cities == b.cities && a.fonts == b.fonts && a.pointed == b.pointed;
}

// Drag-label cadence (#346 experiment). A held drag selects country names afresh (sticky
// place_labels) on its first frame and then once every `cadence` frames; on the frames between,
// the names selected last follow their anchors (reattach_labels). Cadence 0 or 1 selects on every
// frame. `frames_since` counts the drag frames since the last selection, so the next frame is due
// when it reaches cadence - 1.
constexpr bool drag_selection_due(std::size_t frames_since, unsigned cadence) {
    return cadence <= 1 || frames_since + 1 >= cadence;
}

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
