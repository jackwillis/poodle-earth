// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
#include "globe/map_names.hpp"
#include <algorithm>
namespace globe {
LabelPlacement place_map_names(const Camera& camera, const NameSources& sources,
                               std::optional<std::uint32_t> selected, NameSets sets,
                               const NameMeasure& measure, std::span<const std::size_t> kept,
                               NameBuffers& buffers, std::span<PlacedLabel> out) {
    LabelPlacement result;
    if (out.size() < kMaxMapNames)
        return result;
    // Places the cities of tiers first..last into `to`, indexed in the full city list.
    const auto place_cities = [&](std::uint8_t first, std::uint8_t last, NameFace face,
                                  std::span<PlacedLabel> to, std::span<const PlacedLabel> avoid) {
        select_place_labels(*sources.places, sources.cities, camera, buffers.candidates, first,
                            last, selected);
        const auto count = place_labels(camera, buffers.candidates, measure.measure,
                                        measure.use(measure.front_end, face), to, avoid);
        rebase_placed_labels(buffers.candidates, to.first(count));
        return count;
    };
    // Places the leading countries, or the others, after the `from` names already in `out`. The
    // countries of the other pass keep their index with no text, which the placer skips.
    const auto place_countries = [&](bool leading, std::size_t from) {
        buffers.countries.assign(sources.countries.begin(), sources.countries.end());
        for (std::size_t i = 0; i < buffers.countries.size(); ++i) {
            auto& country = buffers.countries[i];
            if (country.leading != leading) {
                country.text = {};
                country.shorter = {};
            } else if (i < sets.longest_forms.size()) {
                country.longest = sets.longest_forms[i];
            }
        }
        return place_labels(camera, buffers.countries, measure.measure,
                            measure.use(measure.front_end, NameFace::country),
                            out.subspan(from, kMaxPlacedLabels - from), buffers.avoid, kept);
    };
    const bool cities = sets.cities && sources.places != nullptr;
    std::size_t used = 0;
    buffers.avoid.clear();
    if (sets.countries) {
        if (sources.scene != nullptr)
            sources.scene->dot_boxes(camera, buffers.avoid, selected);
        used = place_countries(true, 0);
    }
    std::size_t first_class = 0;
    if (cities || (sets.countries && sets.reserve_cities && sources.places != nullptr))
        first_class = place_cities(0, 0, NameFace::large_city, buffers.first, out.first(used));
    const auto first = std::span<const PlacedLabel>(buffers.first).first(first_class);

    if (sets.countries) {
        buffers.avoid.insert(buffers.avoid.end(), out.begin(),
                             out.begin() + static_cast<std::ptrdiff_t>(used));
        buffers.avoid.insert(buffers.avoid.end(), first.begin(), first.end());
        used += place_countries(false, used);
        result.countries = used;
    }
    if (cities) {
        std::copy(first.begin(), first.end(), out.begin() + static_cast<std::ptrdiff_t>(used));
        used += first_class;
        const auto large = place_cities(1, kLastLargeCityTier, NameFace::large_city,
                                        out.subspan(used, kMaxPlacedLabels), out.first(used));
        used += large;
        result.large_cities = first_class + large;
        result.small_cities =
            place_cities(kLastLargeCityTier + 1, kLastPlaceTier, NameFace::small_city,
                         out.subspan(used, kMaxPlacedLabels), out.first(used));
    }
    return result;
}
LabelPlacement reattach_map_names(const Camera& from, const Camera& to, const NameSources& sources,
                                  const LabelPlacement& placement, std::span<PlacedLabel> names) {
    LabelPlacement result;
    if (names.size() < placement.countries + placement.large_cities + placement.small_cities)
        return result;
    // Moves the `count` names at `at`, then closes them up behind the `used` names already moved.
    std::size_t at = 0, used = 0;
    const auto move = [&](std::span<const LabelCandidate> list, std::size_t count) {
        const auto group = names.subspan(at, count);
        const auto kept = reattach_labels(from, to, list, group, names.first(used));
        if (at != used)
            std::copy(group.begin(), group.begin() + static_cast<std::ptrdiff_t>(kept),
                      names.begin() + static_cast<std::ptrdiff_t>(used));
        at += count;
        used += kept;
        return kept;
    };
    result.countries = move(sources.countries, placement.countries);
    result.large_cities = move(sources.cities, placement.large_cities);
    result.small_cities = move(sources.cities, placement.small_cities);
    return result;
}
} // namespace globe
