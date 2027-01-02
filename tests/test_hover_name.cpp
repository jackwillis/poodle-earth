// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
#include "check.hpp"
#include "globe/bytes.hpp"
#include "globe/crc32.hpp"
#include "globe/hover_name.hpp"
#include "globe/places.hpp"
#include <cmath>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>
using namespace globe;

namespace {
struct Spec {
    std::string name;
    double lat, lon;
    std::uint32_t tier;
};
// A version 2 places pack, in qid order.
std::vector<std::uint8_t> pack(const std::vector<Spec>& cities) {
    std::string text;
    for (const auto& c : cities)
        text += c.name;
    std::vector<std::uint8_t> b(24 + cities.size() * 24 + text.size());
    store_le32(b.data(), 0x434c5047); // "GPLC"
    store_le32(b.data() + 4, 2);
    store_le32(b.data() + 8, static_cast<std::uint32_t>(cities.size()));
    store_le32(b.data() + 12, static_cast<std::uint32_t>(text.size()));
    std::uint32_t offset = 0;
    for (std::size_t i = 0; i < cities.size(); ++i) {
        auto* r = b.data() + 24 + i * 24;
        store_le32(r, static_cast<std::uint32_t>(i + 1));
        store_le32(r + 4,
                   static_cast<std::uint32_t>(static_cast<std::int32_t>(cities[i].lon * 1e6)));
        store_le32(r + 8,
                   static_cast<std::uint32_t>(static_cast<std::int32_t>(cities[i].lat * 1e6)));
        store_le32(r + 12, offset);
        store_le32(r + 16, static_cast<std::uint32_t>(cities[i].name.size()));
        store_le32(r + 20, cities[i].tier);
        offset += static_cast<std::uint32_t>(cities[i].name.size());
    }
    std::copy(text.begin(), text.end(),
              b.begin() + static_cast<std::ptrdiff_t>(24 + cities.size() * 24));
    store_le32(b.data() + 20, crc32_extend(crc32(b.data(), 20), b.data() + 24, b.size() - 24));
    return b;
}
std::optional<LabelMetrics> measure(void*, std::string_view, LabelRole) {
    return LabelMetrics{0, 40, 8, 2};
}
ScreenPoint at(const Camera& camera, const Places& places, std::uint32_t id) {
    return to_screen(camera, to_camera_space(camera, to_unit_vector(places.point(id))));
}
} // namespace

int main(int argc, char** argv) {
    const std::string root = argc > 1 ? argv[1] : ".";

    // The dwell: 500 ms stationary, a few pixels of jitter allowed, offered once.
    HoverDwell dwell;
    CHECK(!dwell.due_ms() && !dwell.ready(10000));
    CHECK(dwell.rest({10, 10}, 1000));
    CHECK(dwell.due_ms() == 1500);
    CHECK(!dwell.ready(1499) && dwell.ready(1500));
    CHECK(!dwell.rest({13, 7}, 1200)); // jitter keeps the original start
    CHECK(dwell.due_ms() == 1500);
    CHECK(dwell.rest({14, 10}, 1300)); // beyond the jitter restarts it
    CHECK(dwell.due_ms() == 1800 && !dwell.ready(1500));
    dwell.take();
    CHECK(!dwell.ready(5000) && !dwell.due_ms());
    CHECK(!dwell.rest({15, 10}, 5000) && !dwell.ready(6000)); // still the same rest, not offered
    CHECK(dwell.rest({30, 10}, 6000) && dwell.ready(6500));
    dwell.reset();
    CHECK(!dwell.ready(9000) && !dwell.due_ms());
    CHECK(dwell.rest({30, 10}, 9000)); // after a reset the same spot begins a fresh dwell

    // A new frame rearms a consumed tooltip, but cannot undo an explicit dismissal.
    dwell.take();
    dwell.invalidate();
    CHECK(dwell.rest({30, 10}, 10000) && dwell.due_ms() == 10500);
    dwell.dismiss({30, 10});
    dwell.invalidate();
    CHECK(!dwell.rest({33, 7}, 20000) && !dwell.due_ms() && !dwell.ready(30000));
    CHECK(dwell.rest({34, 10}, 30000) && dwell.due_ms() == 30500);
    dwell.dismiss({34, 10});
    dwell.reset(); // leaving and returning may offer the same position again
    CHECK(dwell.rest({34, 10}, 40000));

    // Cities on a whole globe: two large ones whose names cannot both fit, one small one without a
    // dot at this zoom (#38), one on the far side.
    const auto bytes = pack(
        {{"Alpha", 0, 0, 0}, {"Bravo", 0, 14, 0}, {"Charlie", 25, -10, 3}, {"Delta", 0, 180, 0}});
    const auto places = Places::parse(bytes.data(), bytes.size());
    CHECK(places);
    if (!places)
        return 1;
    auto scene = PlaceScene::create(*places);
    CHECK(scene);
    if (!scene)
        return 1;
    std::ifstream file(root + "/tests/data/countries.gpol", std::ios::binary);
    const std::vector<std::uint8_t> country_bytes((std::istreambuf_iterator<char>(file)), {});
    const auto countries = Countries::parse(country_bytes.data(), country_bytes.size());
    CHECK(countries);
    if (!countries)
        return 1;
    const auto country_scene = CountryScene::create(*countries);
    CHECK(country_scene);
    if (!country_scene)
        return 1;
    Overlays overlays;
    overlays.attach(&*countries, &*country_scene, &*places, &*scene);

    const auto camera_result = make_camera({{0, 0}, 0, 50, 160, 120});
    CHECK(camera_result);
    if (!camera_result)
        return 1;
    const auto camera = *camera_result;
    const auto labels = places->label_candidates();
    CHECK(labels.size() == 4 && labels[2].source == 2 && labels[3].source == 3);
    std::vector<LabelCandidate> candidates;
    select_place_labels(*places, labels, camera, candidates);
    // Charlie's tier is too small for this zoom; Delta is behind the globe.
    CHECK(candidates.size() == 2);
    std::vector<PlacedLabel> placed(kMaxPlacedLabels);
    const auto count = place_labels(camera, candidates, measure, nullptr, placed);
    std::vector<std::uint32_t> drawn;
    note_drawn_cities(candidates, std::span(placed).first(count), drawn);
    // Alpha wins the crowded spot; Bravo's name is dropped by decluttering. The records stay the
    // pack's, though the batch was filtered.
    CHECK(drawn.size() == 1 && drawn[0] == 0);

    const auto alpha = at(camera, *places, 0), bravo = at(camera, *places, 1),
               charlie = at(camera, *places, 2);
    // A drawn name is not repeated; a dot whose name lost its place is named. A city without a dot
    // answers neither the pointer nor a click, until it is the selected one.
    CHECK(!hover_city(overlays, camera, alpha, drawn));
    CHECK(hover_city(overlays, camera, bravo, drawn) == 1);
    CHECK(!hover_city(overlays, camera, charlie, drawn));
    CHECK(!overlays.clickable_at(camera, charlie));
    const auto missed = overlays.click(camera, charlie, Selection{});
    CHECK(missed && missed->kind != Selection::Kind::Place);
    CHECK(overlays.pick(camera, charlie, Selection{}) == missed);
    const Selection charlie_chosen{Selection::Kind::Place, 2};
    CHECK(hover_city(overlays, camera, charlie, drawn, charlie_chosen) == 2);
    CHECK(overlays.clickable_at(camera, charlie, charlie_chosen));
    CHECK(overlays.click(camera, charlie, charlie_chosen) == charlie_chosen);
    CHECK(overlays.pick(camera, charlie, charlie_chosen) == charlie_chosen);
    // Closer in it has a dot like any other.
    const auto close_result = make_camera({{25, -10}, 0, 400, 160, 120});
    CHECK(close_result &&
          hover_city(overlays, *close_result, at(*close_result, *places, 2), {}) == 2);
    // With no names drawn at all (City Names off, or not settled) every selectable dot qualifies.
    CHECK(hover_city(overlays, camera, alpha, {}) == 0);
    // Hover names what a click opens, for adjacent dots and in between.
    for (const auto point : {alpha, bravo, ScreenPoint{86, 60}, ScreenPoint{83, 62},
                             ScreenPoint{bravo.x + 4, bravo.y - 3}}) {
        const auto hovered = hover_city(overlays, camera, point, {});
        CHECK(hovered.has_value());
        if (!hovered)
            continue;
        CHECK(overlays.place_at(camera, point) == hovered);
        const auto picked = overlays.click(camera, point, Selection{});
        CHECK(picked && picked->kind == Selection::Kind::Place && picked->index == *hovered);
        const auto card = overlays.take_card();
        CHECK(card && card->title == places->name(*hovered));
    }
    // Nothing between the dots, off the globe, outside the window, or from a bad pointer.
    CHECK(!hover_city(overlays, camera, {80, 90}, {}));
    CHECK(!hover_city(overlays, camera, {2, 2}, {}));
    CHECK(!hover_city(overlays, camera, {-1e20, -1e20}, {}));
    CHECK(!hover_city(overlays, camera, {std::nan(""), 60}, {}));
    // The far side has a dot but is not pickable from here.
    const auto behind_result = make_camera({{0, 180}, 0, 50, 160, 120});
    CHECK(behind_result);
    if (!behind_result)
        return 1;
    const auto behind = *behind_result;
    CHECK(hover_city(overlays, behind, at(behind, *places, 3), {}) == 3);
    CHECK(!hover_city(overlays, camera, {80, 60 + 49}, {}));
    // A different view no longer has the dot under the old pointer.
    const auto turned_result = make_camera({{0, 40}, 0, 50, 160, 120});
    CHECK(turned_result);
    if (!turned_result)
        return 1;
    const auto turned = *turned_result;
    CHECK(!hover_city(overlays, turned, alpha, {}));
    // Measuring owns the pointer: no names.
    CHECK(!hover_city(overlays, camera, bravo, drawn, {}, true));
    CHECK(hover_city(overlays, camera, bravo, drawn) == 1);

    // Every shipped city stays pickable while selected, hidden or not, through both of the paths
    // the front ends use: pick() on X11 and click() on Classic (#462, #484).
    {
        std::ifstream shipped(root + "/data/cities.gplc", std::ios::binary);
        const std::vector<std::uint8_t> city_bytes((std::istreambuf_iterator<char>(shipped)), {});
        const auto cities = Places::parse(city_bytes.data(), city_bytes.size());
        CHECK(cities);
        if (!cities)
            return 1;
        auto cities_scene = PlaceScene::create(*cities);
        CHECK(cities_scene);
        if (!cities_scene)
            return 1;
        Overlays world;
        world.attach(&*countries, &*country_scene, &*cities, &*cities_scene);
        std::uint32_t hidden = 0;
        for (std::uint32_t id = 0; id < cities->count(); ++id) {
            const auto view = make_camera({cities->point(id), 0, 220, 640, 480});
            CHECK(view);
            if (!view)
                return 1;
            const auto dot = at(*view, *cities, id);
            const Selection chosen{Selection::Kind::Place, id};
            const auto unselected = world.pick(*view, dot, Selection{});
            CHECK(unselected && world.click(*view, dot, Selection{}) == unselected);
            hidden += unselected != chosen;
            CHECK(world.pick(*view, dot, chosen) == chosen);
            CHECK(world.click(*view, dot, chosen) == chosen);
            CHECK(world.place_at(*view, dot, chosen) == id);
        }
        // The check means something only while a whole globe hides most cities.
        CHECK(hidden > cities->count() / 2 && hidden < cities->count());
    }

    // Selection transitions through click(): one place dot inside the test country (id 2).
    {
        const auto dot_bytes = pack({{"Dot", 0, 25, 0}});
        const auto dot_places = Places::parse(dot_bytes.data(), dot_bytes.size());
        CHECK(dot_places);
        if (!dot_places)
            return 1;
        auto dot_scene = PlaceScene::create(*dot_places);
        CHECK(dot_scene);
        if (!dot_scene)
            return 1;
        const auto view_result = make_camera({{0, 26}, 0, 90, 160, 120});
        CHECK(view_result);
        if (!view_result)
            return 1;
        const auto view = *view_result;
        const auto dot = at(view, *dot_places, 0);
        const auto where = [&](double lat, double lon) {
            return to_screen(view, to_camera_space(view, to_unit_vector({lat, lon})));
        };
        const auto sea = where(0, 60);
        const Selection place_zero{Selection::Kind::Place, 0};
        // The front end sends PickResolved through apply() and shows the frame again when the
        // selection changed (Effects::recompose). apply() is not reachable from a host test.
        const auto click = [&](Overlays& o, Model& m, ScreenPoint point) {
            const auto picked = o.click(view, point, m.selection);
            return picked && update(m, PickResolved{*picked}).recompose;
        };
        // A click that waits out the double-click window while measuring.
        std::uint64_t now = 0;
        const auto measure = [&](Model& m, ScreenPoint point) {
            now += 10 * kPickDelayMs;
            update(m, PointerDown{now, point.x, point.y});
            update(m, PointerUp{now});
            return update(m, Tick{now + kPickDelayMs});
        };
        Overlays full;
        full.attach(&*countries, &*country_scene, &*dot_places, &*dot_scene);
        CHECK(full.place_at(view, dot) == 0u);
        CHECK(!full.place_at(view, where(0, 40)));

        // Country -> Place: the country focus is cleared, the redraw decision is true, the place
        // card replaces the country card, and the pointer (#394) replaces the highlight.
        Model m = initial_model(160, 120);
        CHECK(click(full, m, where(0, 40)) && focused_country(m.selection) == 2u);
        const auto country_card_shown = full.take_card();
        CHECK(country_card_shown && country_card_shown->title == "Hole country");
        CHECK(click(full, m, dot)); // redraw: the highlight must go
        CHECK(m.selection == place_zero);
        CHECK(!focused_country(m.selection).has_value() && full.active(m.selection, m.view));
        const auto dot_card = full.take_card();
        CHECK(dot_card && dot_card->title == "Dot");

        // A sea click after a Place clears it as it clears a country (#394): the pointer goes, so
        // the redraw decision is true and the card says nothing is selected rather than naming a
        // place that is no longer marked. A second one has nothing to clear.
        CHECK(click(full, m, sea));
        CHECK(m.selection == Selection{} && !full.active(m.selection, m.view));
        const auto cleared = full.take_card();
        CHECK(cleared && cleared->title == "Selection");
        CHECK(!click(full, m, sea) && !full.take_card());

        // A distance card is not the selected place's card. Measuring with a place selected shows
        // it and keeps the selection; leaving Measure and clearing the place leaves it on screen.
        update(m, PickResolved{place_zero});
        m.camera = view;
        update(m, SetShown{Shown::Measure, true});
        CHECK(measure(m, where(0, 40)).recompose);
        CHECK(measure(m, sea).measured && m.selection == place_zero);
        const auto distance = full.measure_card(m.view, Units::Metric);
        CHECK(distance.title == "Distance" && distance.line_count == 4);
        update(m, SetShown{Shown::Measure, false});
        CHECK(!full.take_card() && m.selection == place_zero);
        {
            const auto kept = full.click(view, sea, m.selection, distance);
            CHECK(kept && *kept == Selection{} && !full.take_card());
            // The first line is still the measurement's: the click did not reuse its text.
            CHECK(distance.lines[0].substr(0, 4) == "From");
            // A country's highlight clears to "nothing selected" over a distance card, as before.
            CHECK(full.click(view, sea, {Selection::Kind::Country, 2}, distance));
            const auto after_country = full.take_card();
            CHECK(after_country && after_country->title == "Selection");
        }
        // Find can put the place's own card up after a measurement. That card is cleared.
        CardLines found_lines{};
        CHECK(full.click(view, sea, m.selection, place_card(*dot_places, 0, found_lines)));
        const auto after_find = full.take_card();
        CHECK(after_find && after_find->title == "Selection");

        // A place hit with the place scene attached but no place table: the place still wins the
        // pick and clears a country focus, but there is no place card, so the card falls through
        // to the country under the pointer.
        Overlays no_table;
        no_table.attach(&*countries, &*country_scene, nullptr, &*dot_scene);
        Model n = initial_model(160, 120);
        update(n, PickResolved{{Selection::Kind::Country, 2}});
        const auto picked = no_table.click(view, dot, n.selection);
        CHECK(picked && *picked == place_zero);
        update(n, PickResolved{*picked});
        CHECK(!focused_country(n.selection).has_value());
        const auto fallthrough = no_table.take_card();
        CHECK(fallthrough && fallthrough->title == "Hole country");
        CHECK(!no_table.take_card());
        // With a Nothing selection the same hit still picks the place and offers the country card.
        const auto from_nothing = no_table.click(view, dot, Selection{});
        CHECK(from_nothing && from_nothing->kind == Selection::Kind::Place);
        const auto from_nothing_card = no_table.take_card();
        CHECK(from_nothing_card && from_nothing_card->title == "Hole country");
    }

    // Without place data nothing is named.
    Overlays bare;
    bare.attach(nullptr, nullptr, nullptr, nullptr);
    CHECK(!hover_city(bare, camera, alpha, {}));
    return TEST_MAIN_RESULT();
}
