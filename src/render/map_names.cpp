// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
#include "globe/map_names.hpp"
#include <algorithm>
namespace globe {
namespace {
// See NameTurns. The caller has checked the room in `out`.
LabelPlacement place_by_turns(const Camera& camera, const NameSources& sources,
                              std::optional<std::uint32_t> selected, const NameSets& sets,
                              const NameMeasure& measure, std::span<const std::size_t> kept,
                              NameBuffers& buffers, std::span<PlacedLabel> out) {
    auto& [cities, countries, avoid, first, order, names] = buffers;
    avoid.clear();
    names.clear();
    if (sources.scene != nullptr)
        sources.scene->dot_boxes(camera, avoid, selected);
    countries.assign(sources.countries.begin(), sources.countries.end());
    order.clear();
    for (std::size_t i = 0; i < countries.size(); ++i) {
        if (i < sets.longest_forms.size())
            countries[i].longest = sets.longest_forms[i];
        order.push_back(i);
    }
    // The leading countries, then the others; in each group first the names a held drag showed,
    // then by rank.
    const auto before = [&](std::size_t a, std::size_t b) {
        const bool kept_a = std::find(kept.begin(), kept.end(), a) != kept.end();
        const bool kept_b = std::find(kept.begin(), kept.end(), b) != kept.end();
        if (countries[a].leading != countries[b].leading)
            return countries[a].leading;
        if (kept_a != kept_b)
            return kept_a;
        return countries[a].priority != countries[b].priority
                   ? countries[a].priority > countries[b].priority
                   : a < b;
    };
    std::sort(order.begin(), order.end(), before);
    const auto leaders = static_cast<std::size_t>(std::count_if(
        countries.begin(), countries.end(), [](const LabelCandidate& c) { return c.leading; }));
    for (auto& country : countries)
        country.roams = !country.leading;
    cities.clear();
    if (sources.places != nullptr && (sets.cities || sets.reserve_cities))
        select_place_labels(*sources.places, sources.cities, camera, cities, 0, kLastPlaceTier,
                            selected);
    std::sort(cities.begin(), cities.end(), [](const LabelCandidate& a, const LabelCandidate& b) {
        return a.priority != b.priority ? a.priority > b.priority : a.source < b.source;
    });

    LabelPlacement result;
    std::size_t country = 0, city = 0;
    const auto is_large = [&](std::size_t place) {
        return sources.places->tier(static_cast<std::uint32_t>(place)) <= kLastLargeCityTier;
    };
    // Setting a face costs the front end work, so it is set only when it changes.
    std::optional<NameFace> face;
    void* context = nullptr;
    const auto use = [&](NameFace next) {
        if (face != next)
            context = measure.use(measure.front_end, next);
        face = next;
        return context;
    };
    // `out` holds the countries; the cities wait in `first` until the countries' number is known.
    std::size_t placed_cities = 0;
    const auto name_countries = [&](std::size_t most, std::size_t end) {
        for (std::size_t n = 0; n < most && country < end; ++country) {
            const auto placed = place_label(camera, countries, order[country], measure.measure,
                                            use(NameFace::country), names, avoid, sources.land);
            if (!placed || result.countries == kMaxPlacedLabels)
                continue;
            names.push_back(*placed);
            out[result.countries++] = *placed;
            ++n;
        }
    };
    const auto name_cities = [&](std::size_t most) {
        for (std::size_t n = 0; n < most && city < cities.size(); ++city) {
            const auto city_face =
                is_large(cities[city].source) ? NameFace::large_city : NameFace::small_city;
            auto placed = place_label(camera, cities, city, measure.measure, use(city_face), names);
            if (!placed || placed_cities == first.size())
                continue;
            placed->candidate = cities[city].source;
            names.push_back(*placed);
            first[placed_cities++] = *placed;
            ++n;
        }
    };
    if (!sets.turns.leading)
        name_countries(leaders, leaders);
    while (country < order.size() || city < cities.size()) {
        name_countries(sets.turns.countries, order.size());
        name_cities(sets.turns.cities);
    }
    if (!sets.cities) // a held drag only keeps their space free
        return result;
    // The large cities go first, as the front ends draw them: a selected small one may have led.
    auto end = out.begin() + static_cast<std::ptrdiff_t>(result.countries);
    for (const bool large : {true, false})
        for (std::size_t i = 0; i < placed_cities; ++i)
            if (is_large(first[i].candidate) == large) {
                *end++ = first[i];
                (large ? result.large_cities : result.small_cities) += 1;
            }
    return result;
}
} // namespace
LabelPlacement place_map_names(const Camera& camera, const NameSources& sources,
                               std::optional<std::uint32_t> selected, NameSets sets,
                               const NameMeasure& measure, std::span<const std::size_t> kept,
                               NameBuffers& buffers, std::span<PlacedLabel> out) {
    LabelPlacement result;
    if (out.size() < kMaxMapNames)
        return result;
    if (sets.turns.on() && sets.countries)
        return place_by_turns(camera, sources, selected, sets, measure, kept, buffers, out);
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
