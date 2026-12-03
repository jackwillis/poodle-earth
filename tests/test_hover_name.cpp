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

    // Cities on a whole globe: two large ones whose names cannot both fit, one small one the zoom
    // never names, one on the far side.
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
    CHECK(candidates.size() == 3); // Charlie's tier is too small for this zoom
    std::vector<PlacedLabel> placed(kMaxPlacedLabels);
    const auto count = place_labels(camera, candidates, measure, nullptr, placed);
    std::vector<std::uint32_t> drawn;
    note_drawn_cities(candidates, std::span(placed).first(count), drawn);
    // Alpha wins the crowded spot; Bravo's name is dropped by decluttering; Delta is behind the
    // globe so the placer drops it too. The records stay the pack's, though the batch was filtered.
    CHECK(drawn.size() == 1 && drawn[0] == 0);

    const auto alpha = at(camera, *places, 0), bravo = at(camera, *places, 1),
               charlie = at(camera, *places, 2);
    // A drawn name is not repeated; a dot whose name lost its place, or never had one, is named.
    CHECK(!hover_city(overlays, camera, alpha, drawn));
    CHECK(hover_city(overlays, camera, bravo, drawn) == 1);
    CHECK(hover_city(overlays, camera, charlie, drawn) == 2);
    // With no names drawn at all (City Names off, or not settled) every selectable dot qualifies.
    CHECK(hover_city(overlays, camera, alpha, {}) == 0);
    // Hover names what a click opens, for adjacent dots and in between.
    for (const auto point : {alpha, bravo, charlie, ScreenPoint{86, 60}, ScreenPoint{83, 62},
                             ScreenPoint{bravo.x + 4, bravo.y - 3}}) {
        const auto hovered = hover_city(overlays, camera, point, {});
        CHECK(hovered.has_value());
        if (!hovered)
            continue;
        CHECK(overlays.place_at(camera, point) == hovered);
        const auto picked = overlays.click(camera, point, Selection{}).picked;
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
    overlays.toggle_measure();
    CHECK(!hover_city(overlays, camera, bravo, drawn));
    overlays.toggle_measure();
    CHECK(hover_city(overlays, camera, bravo, drawn) == 1);

    // Without place data nothing is named.
    Overlays bare;
    bare.attach(nullptr, nullptr, nullptr, nullptr);
    CHECK(!hover_city(bare, camera, alpha, {}));
    return TEST_MAIN_RESULT();
}
