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
    const bool cities = sets.cities && sources.places != nullptr;
    // One pass over the countries whose rank is inside or outside the leading ones. The rest keep
    // their index with an empty text, which the placer skips.
    const auto place_countries = [&](bool leading, std::size_t from) {
        buffers.countries.assign(sources.countries.begin(), sources.countries.end());
        for (auto& country : buffers.countries)
            if ((-country.priority < sets.leading_country_ranks) != leading)
                country.text = {};
        return place_labels(camera, buffers.countries, measure.measure,
                            measure.use(measure.front_end, NameFace::country),
                            out.subspan(from, kMaxPlacedLabels - from), buffers.avoid, kept);
    };
    buffers.avoid.clear();
    if (sets.countries && sources.scene != nullptr)
        sources.scene->dot_boxes(camera, buffers.avoid, selected);
    std::size_t used = 0;
    if (sets.countries && sets.leading_country_ranks > 0)
        used = place_countries(true, 0);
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
} // namespace globe
