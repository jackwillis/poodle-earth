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
    std::size_t first_class = 0;
    if (cities || (sets.countries && sets.reserve_cities && sources.places != nullptr))
        first_class = place_cities(0, 0, NameFace::large_city, buffers.first, {});
    const auto first = std::span<const PlacedLabel>(buffers.first).first(first_class);

    std::size_t used = 0;
    if (sets.countries) {
        buffers.avoid.clear();
        if (sources.scene != nullptr)
            sources.scene->dot_boxes(camera, buffers.avoid, selected);
        buffers.avoid.insert(buffers.avoid.end(), first.begin(), first.end());
        used = result.countries = place_labels(camera, sources.countries, measure.measure,
                                               measure.use(measure.front_end, NameFace::country),
                                               out.first(kMaxPlacedLabels), buffers.avoid, kept);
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
