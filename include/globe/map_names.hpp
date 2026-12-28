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
    // The longest form each country may take, by country index (0 is the ordinary name). Empty: no
    // limit. A held drag passes the forms it showed last, so that a name can shorten during the
    // drag but never switch back and forth. The initializer is for GCC, as in LabelCandidate.
    std::span<const std::uint8_t> longest_forms{}; // NOLINT(readability-redundant-member-init)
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
        // Every dot, the pointer, the leading countries and the first-class cities.
        avoid.reserve(place_count + 1 + 2 * kMaxPlacedLabels);
        first.resize(kMaxPlacedLabels);
    }
    std::vector<LabelCandidate> candidates, countries;
    std::vector<PlacedLabel> avoid, first;
};

// Room for every name one frame can hold: countries, first-class cities, the other large cities
// and the small ones, kMaxPlacedLabels each.
constexpr std::size_t kMaxMapNames = 4 * kMaxPlacedLabels;

// Places one frame's names into `out` (kMaxMapNames entries). The space is claimed in one
// sweep (#38, #342): the leading countries, the first-class cities (tier 0, at most a few dozen on
// Earth), the other countries by rank, the remaining large cities, then small ones. A country whose
// ordinary name does not fit is tried in its reviewed shorter forms before the sweep moves on.
// `kept` lists the country names a held drag showed in its previous frame (see place_labels). The
// result counts the names as they lie in `out`: countries, large cities (first-class ones ahead),
// small cities. Country labels index `sources.countries` and city labels index `sources.cities`.
// The caller sets the result's key.
LabelPlacement place_map_names(const Camera& camera, const NameSources& sources,
                               std::optional<std::uint32_t> selected, NameSets sets,
                               const NameMeasure& measure, std::span<const std::size_t> kept,
                               NameBuffers& buffers, std::span<PlacedLabel> out);

// Moves one frame's names from camera `from` to camera `to`, in place, without choosing or
// measuring (#346; see reattach_labels). Countries keep their space first, then large cities, then
// small ones, so a city name that meets a country name is the one dropped. `names` holds the
// placement's labels as place_map_names laid them out, and the result counts them in the same
// layout. The caller sets the result's key.
LabelPlacement reattach_map_names(const Camera& from, const Camera& to, const NameSources& sources,
                                  const LabelPlacement& placement, std::span<PlacedLabel> names);

// Whether a released drag's names may stay on screen (see ReleasedDragNames): there are some, and
// the reader still wants each kind that is there.
constexpr bool released_names_wanted(const LabelPlacement& placement, bool countries, bool cities) {
    const bool has_cities = placement.large_cities + placement.small_cities != 0;
    return placement.key && (placement.countries != 0 || has_cities) &&
           (placement.countries == 0 || countries) && (!has_cities || cities);
}
} // namespace globe
