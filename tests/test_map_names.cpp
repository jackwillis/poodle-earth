// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// The order map names claim their space in (#38), over the shipped countries and cities. What a
// frame holds is checked from the placed boxes, not from the placer's own bookkeeping.
#include "check.hpp"
#include "globe/countries.hpp"
#include "globe/embedded_countries.hpp"
#include "globe/embedded_places.hpp"
#include "globe/map_names.hpp"
#include "globe/trackball.hpp"
#include <algorithm>
#include <cstdio>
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
    const auto view_at = [](double lat, double lon, double radius) {
        while (lon >= 180)
            lon -= 360;
        return *make_camera({{lat, lon}, 0, radius, 640, 480});
    };
    CHECK(std::count_if(country_names.begin(), country_names.end(),
                        [](const LabelCandidate& c) { return c.leading; }) == 36);
    std::size_t leading_possible = 0, leading_lost = 0;
    std::size_t leading_named = 0, first_class_named = 0, shortened = 0, reserved_views = 0;
    std::vector<PlacedLabel> dots;
    for (const double radius : {192.0, 330.0, 560.0, 1400.0})
        for (int lat = -60; lat <= 60; lat += 20)
            for (int lon = -180; lon < 180; lon += 30) {
                const auto camera = view_at(lat, lon, radius);
                const auto frame = place(camera, {.countries = true, .cities = true}, shown);
                const auto total = frame.countries + frame.large_cities + frame.small_cities;
                CHECK(total <= kMaxMapNames);
                for (std::size_t i = 0; i < total; ++i)
                    for (std::size_t j = i + 1; j < total; ++j)
                        CHECK(!overlap(shown[i].box, shown[j].box));
                // Large cities come before small ones, so each is drawn in the face it was
                // measured in.
                for (std::size_t i = frame.countries; i < total; ++i) {
                    CHECK((tier(shown[i]) <= kLastLargeCityTier) ==
                          (i < frame.countries + frame.large_cities));
                    first_class_named += tier(shown[i]) == 0 ? 1 : 0;
                }

                // The leading countries stand exactly where they would with no city named.
                const auto leaders = [&](const std::vector<PlacedLabel>& names, std::size_t n) {
                    return std::count_if(
                        names.begin(), names.begin() + static_cast<std::ptrdiff_t>(n),
                        [&](const PlacedLabel& l) { return country_names[l.candidate].leading; });
                };
                const auto alone = place(camera, {.countries = true}, none);
                const auto lead = leaders(none, alone.countries);
                CHECK(leaders(shown, frame.countries) == lead);
                CHECK(std::equal(none.begin(), none.begin() + lead, shown.begin()));
                leading_named += static_cast<std::size_t>(lead);
                for (std::size_t i = 0; i < country_names.size(); ++i) {
                    if (!country_names[i].leading)
                        continue;
                    const LabelCandidate one[] = {country_names[i]};
                    PlacedLabel fit[1];
                    if (place_labels(camera, one, measure, use(&faces, NameFace::country), fit) ==
                        0)
                        continue;
                    ++leading_possible;
                    leading_lost +=
                        std::none_of(none.begin(), none.begin() + lead,
                                     [&](const PlacedLabel& l) { return l.candidate == i; });
                }

                // A shorter form is written only where the ordinary name, at its own spot, would
                // meet a dot or another name, or leave the globe.
                scene->dot_boxes(camera, dots);
                for (std::size_t i = 0; i < frame.countries; ++i) {
                    if (shown[i].form == 0)
                        continue;
                    ++shortened;
                    const auto& country = country_names[shown[i].candidate];
                    CHECK(!label_form(country, shown[i].form).empty());
                    auto only = country;
                    only.shorter = {};
                    const LabelCandidate ordinary[] = {only};
                    PlacedLabel fit[1];
                    if (place_labels(camera, ordinary, measure, use(&faces, NameFace::country),
                                     fit) == 0)
                        continue; // it would leave the globe
                    bool met = false;
                    for (std::size_t j = 0; j < frame.countries + frame.large_cities; ++j)
                        met |= j != i && overlap(fit[0].box, shown[j].box);
                    for (const auto& dot : dots)
                        met |= overlap(fit[0].box, dot.box);
                    CHECK(met);
                }

                // The first frame of a held drag draws no city, and its country names already
                // stand, in the same form, where the released view will put them.
                const std::vector<std::uint8_t> no_limit(country_names.size(), 0);
                const auto drag = place(
                    camera, {.countries = true, .reserve_cities = true, .longest_forms = no_limit},
                    held);
                CHECK(drag.large_cities == 0 && drag.small_cities == 0);
                CHECK(drag.countries == frame.countries &&
                      std::equal(held.begin(),
                                 held.begin() + static_cast<std::ptrdiff_t>(drag.countries),
                                 shown.begin()));
                // The reservation is what does it: without it some view would differ.
                reserved_views +=
                    alone.countries != frame.countries ||
                    !std::equal(none.begin(),
                                none.begin() + static_cast<std::ptrdiff_t>(alone.countries),
                                shown.begin());
            }
    CHECK(leading_named > 1000 && first_class_named > 200 && shortened > 50);
    CHECK(reserved_views > 50);
    // A dot or another name seldom leaves a leading country unnamed (#38). With only the four usual
    // steps about one in six was.
    std::printf("leading names left out: %zu of %zu\n", leading_lost, leading_possible);
    CHECK(leading_possible > 1000 && leading_lost * 10 < leading_possible);

    // Countries and cities by turns (#38, experiment), leading countries first and not.
    const auto land = CountryScene::create(*countries);
    CHECK(land.has_value());
    if (!land)
        return TEST_MAIN_RESULT();
    NameSources mapped = sources;
    mapped.land = &*land;
    std::size_t usual_names[2] = {}, turn_names[2][2] = {};
    for (const double radius : {192.0, 330.0, 560.0})
        for (int lat = -40; lat <= 60; lat += 20)
            for (int lon = -180; lon < 180; lon += 30) {
                const auto camera = view_at(lat, lon, radius);
                const auto usual = place(camera, {.countries = true, .cities = true}, none);
                usual_names[0] += usual.countries;
                usual_names[1] += usual.large_cities + usual.small_cities;
                for (const bool all : {false, true}) {
                    const NameTurns turns{1, 1, all};
                    const auto by_turns = [&](NameSets sets, std::vector<PlacedLabel>& out) {
                        return place_map_names(camera, mapped, std::nullopt, sets, measuring, {},
                                               buffers, out);
                    };
                    const auto frame =
                        by_turns({.countries = true, .cities = true, .turns = turns}, shown);
                    const auto total = frame.countries + frame.large_cities + frame.small_cities;
                    turn_names[all ? 1 : 0][0] += frame.countries;
                    turn_names[all ? 1 : 0][1] += total - frame.countries;
                    for (std::size_t i = 0; i < total; ++i)
                        for (std::size_t j = i + 1; j < total; ++j)
                            CHECK(!overlap(shown[i].box, shown[j].box));
                    for (std::size_t i = frame.countries; i < total; ++i)
                        CHECK((tier(shown[i]) <= kLastLargeCityTier) ==
                              (i < frame.countries + frame.large_cities));
                    // A country that steps aside never stands on another one.
                    for (std::size_t i = 0; i < frame.countries; ++i) {
                        const auto& country = country_names[shown[i].candidate];
                        if (country.leading)
                            continue;
                        const auto& box = shown[i].box;
                        const auto at = unproject_to_sphere(
                            camera, {(box.left + box.right) / 2.0, (box.top + box.bottom) / 2.0});
                        const auto owner = land->pick(from_unit_vector(
                            camera.right * at.x + camera.up * at.y + camera.forward * at.z));
                        const auto anchor = label_point(camera, country.anchor);
                        const bool moved =
                            anchor && (std::abs((box.left + box.right) / 2.0 - anchor->x) > 2 ||
                                       std::abs((box.top + box.bottom) / 2.0 - anchor->y) > 2);
                        CHECK(!moved || !owner || *owner == shown[i].candidate);
                        // Nor is a landlocked one named at sea.
                        for (const std::string_view inland :
                             {"Lesotho", "Eswatini", "Rwanda", "Burundi", "Zambia", "Nepal"})
                            CHECK(owner || country.text != inland);
                    }
                    // A held drag shows the same country names and no city.
                    const auto drag =
                        by_turns({.countries = true, .reserve_cities = true, .turns = turns}, held);
                    CHECK(drag.large_cities + drag.small_cities == 0 &&
                          drag.countries == frame.countries &&
                          std::equal(held.begin(),
                                     held.begin() + static_cast<std::ptrdiff_t>(drag.countries),
                                     shown.begin()));
                }
            }
    std::printf("countries and cities named: usual %zu %zu, by turns %zu %zu, all %zu %zu\n",
                usual_names[0], usual_names[1], turn_names[0][0], turn_names[0][1],
                turn_names[1][0], turn_names[1][1]);
    CHECK(turn_names[0][0] > usual_names[0] && turn_names[1][1] > turn_names[0][1]);

    // A held drag: a name may shorten but never lengthens again until release, and what the
    // released view shows does not depend on the drag. Without the limits some name would lengthen.
    std::size_t lengthened[2] = {}, shortened_in_drag = 0;
    for (const bool limited : {false, true})
        for (const double lat : {-20.0, 10.0, 35.0, 50.0}) {
            std::vector<std::uint8_t> limits(country_names.size(), 0);
            std::vector<int> last(country_names.size(), -1);
            std::vector<std::size_t> kept(kMaxPlacedLabels);
            LabelPlacement placement;
            for (int step = 0; step < 360; ++step) {
                const auto n = previous_country_candidates(placement, held, kept);
                hold_name_forms(true, step > 0, placement, held, limits);
                placement = place_map_names(
                    view_at(lat, -180 + step, 220), sources, std::nullopt,
                    {.countries = true,
                     .reserve_cities = true,
                     .longest_forms = limited ? std::span<const std::uint8_t>(limits)
                                              : std::span<const std::uint8_t>()},
                    measuring, std::span<const std::size_t>(kept).first(n), buffers, held);
                placement.key = LabelPlacementKey{};
                for (std::size_t i = 0; i < placement.countries; ++i) {
                    auto& before = last[held[i].candidate];
                    lengthened[limited ? 1 : 0] += held[i].form < before ? 1 : 0;
                    shortened_in_drag += limited && before >= 0 && held[i].form > before ? 1 : 0;
                    before = held[i].form;
                }
            }
            hold_name_forms(false, true, placement, held, limits);
            const auto end = view_at(lat, 179, 220);
            const auto released =
                place(end, {.countries = true, .cities = true, .longest_forms = limits}, shown);
            const auto fresh = place(end, {.countries = true, .cities = true}, none);
            CHECK(released.countries == fresh.countries &&
                  released.large_cities == fresh.large_cities &&
                  std::equal(shown.begin(),
                             shown.begin() +
                                 static_cast<std::ptrdiff_t>(fresh.countries + fresh.large_cities),
                             none.begin()));
        }
    CHECK(lengthened[0] > 10 && lengthened[1] == 0 && shortened_in_drag > 0);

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

    // Names that follow a held drag between choices (#346 experiment), from a whole globe to a
    // regional view: every one stays with its place, none covers another, and a name is dropped
    // only for leaving the view or for one that goes ahead of it.
    std::size_t moved_cities = 0, dropped_for_country = 0;
    for (const double radius : {202.0, 408.0, 900.0, 2000.0})
        for (int lon = -180; lon < 180; lon += 30) {
            const auto from = view_at(20, lon, radius);
            const double step = 6 * 57.3 / radius; // about 6 pixels a frame
            const auto frame = place(from, {.countries = true, .cities = true}, shown);
            const auto total = frame.countries + frame.large_cities + frame.small_cities;
            const auto before = shown;
            for (int n = 1; n <= 3; ++n) {
                const auto to = view_at(20, lon + n * step, radius);
                held = before;
                const auto now = reattach_map_names(from, to, sources, frame, held);
                const auto left = now.countries + now.large_cities + now.small_cities;
                CHECK(!now.key && left <= total);
                moved_cities += left - now.countries;
                const auto anchor = [&](const Camera& camera, std::size_t i, std::size_t split,
                                        const std::vector<PlacedLabel>& names) {
                    const auto& list = i < split ? country_names : city_names;
                    return label_point(camera, list[names[i].candidate].anchor);
                };
                for (std::size_t i = 0; i < left; ++i) {
                    if (i >= now.countries)
                        CHECK((tier(held[i]) <= kLastLargeCityTier) ==
                              (i < now.countries + now.large_cities));
                    for (std::size_t j = i + 1; j < left; ++j)
                        CHECK(!overlap(held[i].box, held[j].box));
                }
                // Walk both lists together: they keep one order.
                std::size_t at = 0;
                for (std::size_t i = 0; i < total; ++i) {
                    const bool country = i < frame.countries;
                    if (at < left && country == (at < now.countries) &&
                        held[at].candidate == before[i].candidate) {
                        const auto p = anchor(from, i, frame.countries, before);
                        const auto q = anchor(to, at, now.countries, held);
                        CHECK(p && q);
                        if (p && q) {
                            const int dx = static_cast<int>(q->x) - static_cast<int>(p->x);
                            const int dy = static_cast<int>(q->y) - static_cast<int>(p->y);
                            CHECK(held[at].box.left == before[i].box.left + dx &&
                                  held[at].box.top == before[i].box.top + dy);
                            CHECK(held[at].box.right == before[i].box.right + dx &&
                                  held[at].form == before[i].form);
                        }
                        ++at;
                        continue;
                    }
                    if (country)
                        continue;
                    // A dropped city: would its box have met a country's?
                    const auto p = anchor(from, i, frame.countries, before);
                    const auto q = anchor(to, i, frame.countries, before);
                    if (!p || !q)
                        continue;
                    auto box = before[i].box;
                    const int dx = static_cast<int>(q->x) - static_cast<int>(p->x);
                    const int dy = static_cast<int>(q->y) - static_cast<int>(p->y);
                    box = {box.left + dx, box.top + dy, box.right + dx, box.bottom + dy};
                    for (std::size_t j = 0; j < now.countries; ++j)
                        dropped_for_country += overlap(box, held[j].box) ? 1 : 0;
                }
                CHECK(at == left);
                // Countries move as they would with no city named.
                none = before;
                LabelPlacement countries_only;
                countries_only.countries = frame.countries;
                CHECK(reattach_map_names(from, to, sources, countries_only, none).countries ==
                      now.countries);
            }
        }
    CHECK(moved_cities > 0 && dropped_for_country > 0);
    // Storage shorter than the placement says is refused, not read past.
    LabelPlacement three;
    three.countries = 3;
    CHECK(reattach_map_names(view_at(0, 0, 202), view_at(0, 1, 202), sources, three,
                             std::span(held).first(2))
              .countries == 0);

    // A released drag's names stay only while the reader wants each kind that is up.
    LabelPlacement up;
    up.countries = 2;
    CHECK(!up.still_wanted(true, true, 0)); // never placed
    up.key = LabelPlacementKey{};
    CHECK(up.still_wanted(true, false, 0) && !up.still_wanted(false, true, 0));
    up.small_cities = 1;
    CHECK(up.still_wanted(true, true, 0) && !up.still_wanted(true, false, 0));
    up.countries = 0;
    CHECK(up.still_wanted(false, true, 0));
    up.small_cities = 0;
    CHECK(!up.still_wanted(true, true, 0));
    return TEST_MAIN_RESULT();
}
