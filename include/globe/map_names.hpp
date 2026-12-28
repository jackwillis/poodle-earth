// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// Which map names go first, decided once for both front ends (#38, #114). The front end keeps its
// fonts, its drawing and the storage; this chooses the order in which names claim their space.
#pragma once
#include "globe/label_cache.hpp"
#include "globe/label_layout.hpp"
#include "globe/places.hpp"
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>
namespace globe {

// The three faces map names are measured and drawn in.
enum class NameFace : std::uint8_t { country, large_city, small_city };

// How a front end measures: `use` makes a face current and returns the context `measure` takes
// for it. The context must stay valid until the next `use`.
struct NameMeasure {
    void* (*use)(void* front_end, NameFace face);
    void* front_end;
    MeasureLabel measure;
};

// What to name in one frame. `countries` and `cities` are drawn. `reserve_cities`: the reader wants
// city names, but this frame cannot show them because a drag is held. Country names then leave the
// first-class cities' space free, so none has to move or vanish when the drag ends.
struct NameSets {
    bool countries = false, cities = false, reserve_cities = false;
    // Research (#38), not adopted: countries of the best N Natural Earth label ranks claim their
    // space before the first-class cities, the other countries after them. 0: every city first.
    int leading_country_ranks = 0;
};

// The atlas a frame's names come from. `places` and `scene` may be null.
struct NameSources {
    std::span<const LabelCandidate> countries;
    const Places* places = nullptr;
    std::span<const LabelCandidate> cities; // Places::label_candidates(), all of them
    const PlaceScene* scene = nullptr;      // the dots country names keep clear of
};

// Storage kept between frames; construct once, so placing never allocates.
struct NameBuffers {
    explicit NameBuffers(std::size_t place_count) {
        candidates.reserve(kMaxLabelCandidates);
        countries.reserve(kMaxLabelCandidates);
        avoid.reserve(place_count + 1 + kMaxPlacedLabels); // every dot, the pointer, first names
        first.resize(kMaxPlacedLabels);
    }
    std::vector<LabelCandidate> candidates, countries;
    std::vector<PlacedLabel> avoid, first;
};

// Room for every name one frame can hold: countries, first-class cities, the other large cities
// and the small ones, kMaxPlacedLabels each.
constexpr std::size_t kMaxMapNames = 4 * kMaxPlacedLabels;

// Places one frame's names into `out` (kMaxMapNames entries). The space is claimed in this order:
// the first-class cities (tier 0, at most a few dozen on Earth), then countries, then the remaining
// large cities, then small ones. A first-class city's name can only sit beside its dot, while a
// country's can step aside, so the city goes first. `kept` lists the country names a held drag
// showed in its previous frame (see place_labels). The result counts the names as they lie in
// `out`: countries, large cities (first-class ones ahead), small cities. Country labels index
// `sources.countries` and city labels index `sources.cities`. The caller sets the result's key.
LabelPlacement place_map_names(const Camera& camera, const NameSources& sources,
                               std::optional<std::uint32_t> selected, NameSets sets,
                               const NameMeasure& measure, std::span<const std::size_t> kept,
                               NameBuffers& buffers, std::span<PlacedLabel> out);
} // namespace globe
