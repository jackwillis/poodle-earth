// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// The order map names claim their space in (#38), over the shipped countries and cities. What a
// frame holds is checked from the placed boxes, not from the placer's own bookkeeping.
#include "check.hpp"
#include "globe/countries.hpp"
#include "globe/embedded_countries.hpp"
#include "globe/embedded_places.hpp"
#include "globe/map_names.hpp"
#include <algorithm>
#include <string_view>
using namespace globe;
namespace {
// Seven pixels a letter for countries, six for large cities, five for small ones.
struct Faces {
    int width[3] = {7, 6, 5};
    int current = 0;
};
void* use(void* faces, NameFace face) {
    static_cast<Faces*>(faces)->current = static_cast<int>(face);
    return faces;
}
std::optional<LabelMetrics> measure(void* faces, std::string_view text, LabelRole) {
    const auto& f = *static_cast<const Faces*>(faces);
    return LabelMetrics{0, static_cast<int>(text.size()) * f.width[f.current], 9, 3};
}
bool overlap(const LabelBox& a, const LabelBox& b) {
    return a.left < b.right && b.left < a.right && a.top < b.bottom && b.top < a.bottom;
}
} // namespace
int main() {
    const auto countries = Countries::parse(kEmbeddedCountriesData, kEmbeddedCountriesSize);
    const auto places = Places::parse(kEmbeddedPlacesData, kEmbeddedPlacesSize);
    CHECK(countries && places);
    if (!countries || !places)
        return TEST_MAIN_RESULT();
    const auto scene = PlaceScene::create(*places);
    CHECK(scene.has_value());
    if (!scene)
        return TEST_MAIN_RESULT();
    const auto country_names = countries->label_candidates();
    const auto city_names = places->label_candidates();
    const NameSources sources{country_names, &*places, city_names, &*scene};
    Faces faces;
    const NameMeasure measuring{use, &faces, measure};
    NameBuffers buffers(places->count());
    std::vector<PlacedLabel> shown(kMaxMapNames), held(kMaxMapNames), none(kMaxMapNames);
    const auto place = [&](const Camera& camera, NameSets sets, std::vector<PlacedLabel>& out,
                           std::optional<std::uint32_t> selected = std::nullopt) {
        return place_map_names(camera, sources, selected, sets, measuring, {}, buffers, out);
    };
    const auto tier = [&](const PlacedLabel& label) {
        return places->tier(static_cast<std::uint32_t>(label.candidate));
    };
    std::size_t first_class_named = 0, first_class_alone = 0, reserved_views = 0;
    for (const double radius : {192.0, 330.0, 560.0, 1400.0})
        for (int lat = -60; lat <= 60; lat += 20)
            for (int lon = -180; lon < 180; lon += 30) {
                const auto camera = *make_camera(
                    {{static_cast<double>(lat), static_cast<double>(lon)}, 0, radius, 640, 480});
                const auto frame = place(camera, {.countries = true, .cities = true}, shown);
                const auto total = frame.countries + frame.large_cities + frame.small_cities;
                CHECK(total <= kMaxMapNames);
                for (std::size_t i = 0; i < total; ++i)
                    for (std::size_t j = i + 1; j < total; ++j)
                        CHECK(!overlap(shown[i].box, shown[j].box));
                // Large cities come before small ones, so each is drawn in the face it was
                // measured in.
                for (std::size_t i = frame.countries; i < total; ++i)
                    CHECK((tier(shown[i]) <= kLastLargeCityTier) ==
                          (i < frame.countries + frame.large_cities));

                // Turning country names off frees no first-class city: none was waiting for one.
                const auto alone = place(camera, {.cities = true}, none);
                CHECK(alone.countries == 0);
                const auto count_first = [&](const std::vector<PlacedLabel>& names,
                                             const LabelPlacement& p) {
                    return static_cast<std::size_t>(std::count_if(
                        names.begin() + static_cast<std::ptrdiff_t>(p.countries),
                        names.begin() + static_cast<std::ptrdiff_t>(p.countries + p.large_cities),
                        [&](const PlacedLabel& label) { return tier(label) == 0; }));
                };
                first_class_named += count_first(shown, frame);
                first_class_alone += count_first(none, alone);
                CHECK(count_first(shown, frame) == count_first(none, alone));

                // A held drag draws no city, and its country names already stand where the
                // released view will put them.
                const auto drag = place(camera, {.countries = true, .reserve_cities = true}, held);
                CHECK(drag.large_cities == 0 && drag.small_cities == 0);
                CHECK(drag.countries == frame.countries);
                CHECK(std::equal(held.begin(),
                                 held.begin() + static_cast<std::ptrdiff_t>(drag.countries),
                                 shown.begin()));
                // Research order: countries of the best ranks go ahead of the first-class cities.
                // They stand exactly as if no city were named, nothing overlaps, and a drag agrees.
                const auto leading = [&](const std::vector<PlacedLabel>& names, std::size_t n) {
                    return std::count_if(names.begin(),
                                         names.begin() + static_cast<std::ptrdiff_t>(n),
                                         [&](const PlacedLabel& label) {
                                             return country_names[label.candidate].priority > -3;
                                         });
                };
                const NameSets mixed{.countries = true, .cities = true, .leading_country_ranks = 3};
                const auto plain = place(camera, {.countries = true}, none);
                const auto lead = leading(none, plain.countries);
                const auto both = place(camera, mixed, held);
                CHECK(leading(held, both.countries) == lead);
                CHECK(std::equal(none.begin(), none.begin() + lead, held.begin()));
                for (std::size_t i = 0; i < both.countries + both.large_cities; ++i)
                    for (std::size_t j = i + 1; j < both.countries + both.large_cities; ++j)
                        CHECK(!overlap(held[i].box, held[j].box));
                const auto mixed_drag = place(
                    camera, {.countries = true, .reserve_cities = true, .leading_country_ranks = 3},
                    none);
                CHECK(mixed_drag.countries == both.countries &&
                      std::equal(none.begin(),
                                 none.begin() + static_cast<std::ptrdiff_t>(both.countries),
                                 held.begin()));

                // The reservation is what does it: without it some view would differ.
                const auto free = place(camera, {.countries = true}, held);
                reserved_views +=
                    free.countries != frame.countries ||
                    !std::equal(held.begin(),
                                held.begin() + static_cast<std::ptrdiff_t>(free.countries),
                                shown.begin());
            }
    CHECK(first_class_named == first_class_alone && first_class_named > 300);
    CHECK(reserved_views > 50);

    // A country name the drag showed before goes ahead of better-ranked ones: name every country in
    // turn as kept, and each that is in view and fits alone is placed.
    {
        const auto view = *make_camera({{45, 15}, 0, 192, 640, 480});
        std::size_t missing = 0, rescued = 0;
        const auto usual = place(view, {.countries = true, .reserve_cities = true}, shown);
        for (std::size_t id = 0; id < country_names.size(); ++id) {
            const auto has = [&](const std::vector<PlacedLabel>& names, std::size_t count) {
                return std::any_of(names.begin(),
                                   names.begin() + static_cast<std::ptrdiff_t>(count),
                                   [&](const PlacedLabel& label) { return label.candidate == id; });
            };
            if (has(shown, usual.countries))
                continue;
            ++missing;
            const std::size_t kept[] = {id};
            const auto with = place_map_names(view, sources, std::nullopt,
                                              {.countries = true, .reserve_cities = true},
                                              measuring, kept, buffers, held);
            rescued += has(held, with.countries) ? 1 : 0;
        }
        CHECK(missing > 0 && rescued > 5);
    }

    // Without a city pack, countries are named as before; too little room places nothing.
    const auto camera = *make_camera({{20, 10}, 0, 192, 640, 480});
    const auto bare = place_map_names(camera, {country_names, nullptr, {}, nullptr}, std::nullopt,
                                      {.countries = true, .cities = true, .reserve_cities = true},
                                      measuring, {}, buffers, shown);
    CHECK(bare.countries > 0 && bare.large_cities == 0 && bare.small_cities == 0);
    // Nothing is left in the buffers from the frame before.
    NameBuffers fresh(0);
    const auto again = place_map_names(camera, {country_names, nullptr, {}, nullptr}, std::nullopt,
                                       {.countries = true}, measuring, {}, fresh, held);
    CHECK(again.countries == bare.countries);
    CHECK(std::equal(held.begin(), held.begin() + static_cast<std::ptrdiff_t>(again.countries),
                     shown.begin()));
    const auto cramped = place_map_names(
        camera, sources, std::nullopt, {.countries = true, .cities = true}, measuring, {}, buffers,
        std::span<PlacedLabel>(shown).first(kMaxMapNames - 1));
    CHECK(cramped.countries == 0 && cramped.large_cities == 0);
    return TEST_MAIN_RESULT();
}
