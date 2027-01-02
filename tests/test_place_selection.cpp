// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// Which cities reach the label placer when a catalog is denser than its candidate limit (#38).
#include "check.hpp"
#include "globe/bytes.hpp"
#include "globe/crc32.hpp"
#include "globe/places.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>
using namespace globe;

namespace {
struct City {
    double lat, lon;
    std::uint32_t tier;
};
std::vector<std::uint8_t> pack(const std::vector<City>& cities) {
    const std::size_t table = 24 + cities.size() * 24;
    std::vector<std::uint8_t> b(table + cities.size(), 'x');
    store_le32(b.data(), 0x434c5047); // "GPLC"
    store_le32(b.data() + 4, 2);
    store_le32(b.data() + 8, static_cast<std::uint32_t>(cities.size()));
    store_le32(b.data() + 12, static_cast<std::uint32_t>(cities.size()));
    store_le32(b.data() + 16, 0);
    for (std::size_t i = 0; i < cities.size(); ++i) {
        auto* r = b.data() + 24 + i * 24;
        const auto micro = [](double degrees) {
            return static_cast<std::uint32_t>(
                static_cast<std::int32_t>(std::lround(degrees * 1e6)));
        };
        store_le32(r, static_cast<std::uint32_t>(i + 1));
        store_le32(r + 4, micro(cities[i].lon));
        store_le32(r + 8, micro(cities[i].lat));
        store_le32(r + 12, static_cast<std::uint32_t>(i));
        store_le32(r + 16, 1);
        store_le32(r + 20, cities[i].tier);
    }
    store_le32(b.data() + 20, crc32_extend(crc32(b.data(), 20), b.data() + 24, b.size() - 24));
    return b;
}
std::optional<LabelMetrics> measure(void*, std::string_view text, LabelRole) {
    return LabelMetrics{0, 6 * static_cast<int>(text.size()), 8, 2};
}
std::vector<std::uint32_t> sources(const std::vector<LabelCandidate>& labels) {
    std::vector<std::uint32_t> out;
    for (const auto& label : labels)
        out.push_back(label.source);
    return out;
}
// The stated rule, written the slow way: sort every eligible city, keep the first 256.
std::vector<std::uint32_t> expected(const Places& places, const Camera& camera, std::size_t& left) {
    struct Row {
        int tier;
        double depth;
        std::uint32_t id;
    };
    std::vector<Row> rows;
    for (std::uint32_t i = 0; i < places.count(); ++i) {
        const auto v = to_camera_space(camera, to_unit_vector(places.point(i)));
        const auto p = to_screen(camera, v);
        if (v.z >= 0 && p.x >= 0 && p.x < camera.width && p.y >= 0 && p.y < camera.height)
            rows.push_back({places.tier(i), v.z, i});
    }
    std::sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) {
        if (a.tier != b.tier)
            return a.tier < b.tier;
        return a.depth != b.depth ? a.depth > b.depth : a.id < b.id;
    });
    left = rows.size() - std::min(rows.size(), kMaxLabelCandidates);
    rows.resize(rows.size() - left);
    std::vector<std::uint32_t> ids;
    for (const auto& row : rows)
        ids.push_back(row.id);
    std::sort(ids.begin(), ids.end());
    return ids;
}
} // namespace

int main(int argc, char** argv) {
    const std::string root = argc > 1 ? argv[1] : ".";
    std::vector<LabelCandidate> picked;
    picked.reserve(kMaxLabelCandidates);
    const auto* const storage = picked.data();

    // The shipped pack: leaving hidden cities out of the batch changes no label.
    std::ifstream file(root + "/data/cities.gplc", std::ios::binary);
    std::vector<std::uint8_t> shipped((std::istreambuf_iterator<char>(file)), {});
    const auto cities = Places::parse(shipped.data(), shipped.size());
    CHECK(cities);
    if (!cities)
        return 1;
    const auto all = cities->label_candidates();
    std::size_t labels = 0;
    for (const double zoom : {0.5, 0.9, 1.6, 3.0, 12.0})
        for (int lat = -60; lat <= 60; lat += 30)
            for (int lon = -180; lon < 180; lon += 30)
                for (const bool large : {true, false}) {
                    const auto camera =
                        make_camera({{double(lat), double(lon)}, 0, 440 * zoom, 480, 440});
                    CHECK(camera);
                    if (!camera)
                        return 1;
                    const std::uint8_t first = large ? 0 : kLastLargeCityTier + 1;
                    const std::uint8_t last = large ? kLastLargeCityTier : kLastPlaceTier;
                    // Every city of these classes in view, and as many hidden ones as a batch
                    // holds.
                    const auto wanted = [&](std::uint32_t i) {
                        return cities->tier(i) >= first &&
                               cities->tier(i) <= std::min(last, max_place_tier(*camera));
                    };
                    std::size_t room = kMaxLabelCandidates;
                    for (std::uint32_t i = 0; i < cities->count(); ++i)
                        room -= wanted(i) && label_point(*camera, all[i].anchor) ? 1 : 0;
                    std::vector<LabelCandidate> unfiltered;
                    for (std::uint32_t i = 0; i < cities->count(); ++i) {
                        if (!wanted(i))
                            continue;
                        const bool shown = label_point(*camera, all[i].anchor).has_value();
                        if (shown || room > 0)
                            unfiltered.push_back(all[i]);
                        room -= !shown && room > 0 ? 1 : 0;
                    }
                    CHECK(unfiltered.size() <= kMaxLabelCandidates);
                    CHECK(select_place_labels(*cities, all, *camera, picked, first, last) == 0);
                    std::vector<PlacedLabel> a(kMaxPlacedLabels), b(kMaxPlacedLabels);
                    a.resize(place_labels(*camera, unfiltered, measure, nullptr, a));
                    b.resize(place_labels(*camera, picked, measure, nullptr, b));
                    CHECK(a.size() == b.size());
                    for (std::size_t i = 0; i < std::min(a.size(), b.size()); ++i)
                        CHECK(unfiltered[a[i].candidate].source == picked[b[i].candidate].source &&
                              a[i].box == b[i].box);
                    labels += b.size();
                }
    CHECK(labels > 500);

    // A thousand cities behind the globe come first in the pack; the three in view still get in.
    const auto view = make_camera({{0, 0}, 0, 1600, 480, 440});
    CHECK(view && max_place_tier(*view) == kLastPlaceTier);
    if (!view)
        return 1;
    std::vector<City> hidden;
    for (int i = 0; i < 1000; ++i)
        hidden.push_back({-50 + i * 0.1, 170, 3});
    for (const double lon : {-3.0, 0.0, 3.0})
        hidden.push_back({0, lon, 3});
    const auto hidden_bytes = pack(hidden);
    const auto far = Places::parse(hidden_bytes.data(), hidden_bytes.size());
    CHECK(far);
    if (!far)
        return 1;
    CHECK(select_place_labels(*far, far->label_candidates(), *view, picked) == 0);
    CHECK(sources(picked) == (std::vector<std::uint32_t>{1000, 1001, 1002}));

    // Seven hundred in view, all four tiers, in two opposite pack orders: the same places stay.
    std::vector<City> dense;
    for (int i = 0; i < 700; ++i)
        dense.push_back({-6.0 + (i * 37 % 700) * 12.0 / 700, -6.0 + (i * 53 % 701) * 12.0 / 701,
                         i % 10 == 0 ? static_cast<std::uint32_t>(i / 10 % 3) : 3});
    std::vector<City> reversed(dense.rbegin(), dense.rend());
    const auto dense_bytes = pack(dense), reversed_bytes = pack(reversed);
    const auto forward = Places::parse(dense_bytes.data(), dense_bytes.size());
    const auto backward = Places::parse(reversed_bytes.data(), reversed_bytes.size());
    CHECK(forward && backward);
    if (!forward || !backward)
        return 1;
    std::size_t left = 0;
    const auto want = expected(*forward, *view, left);
    CHECK(left > 100 && want.size() == kMaxLabelCandidates);
    const auto dense_labels = forward->label_candidates();
    CHECK(select_place_labels(*forward, dense_labels, *view, picked) == left);
    CHECK(sources(picked) == want);
    for (std::uint32_t i = 0; i < 700; i += 10) // every larger city in view is kept
        if (label_point(*view, dense_labels[i].anchor))
            CHECK(std::find(want.begin(), want.end(), i) != want.end());
    CHECK(select_place_labels(*backward, backward->label_candidates(), *view, picked) == left);
    auto mirrored = sources(picked);
    std::reverse(mirrored.begin(), mirrored.end());
    for (auto& id : mirrored)
        id = 699 - id;
    CHECK(mirrored == want);
    // The placer accepts the full batch, and the frame loop's reserved storage was never replaced.
    std::vector<PlacedLabel> placed(kMaxPlacedLabels);
    CHECK(place_labels(*view, picked, measure, nullptr, placed) > 0);
    CHECK(picked.data() == storage);

    // Cities at one point differ only by Wikidata number: the lower numbers stay.
    std::vector<City> same(kMaxLabelCandidates + 20, City{1, 1, 3});
    const auto same_bytes = pack(same);
    const auto stacked = Places::parse(same_bytes.data(), same_bytes.size());
    CHECK(stacked);
    if (!stacked)
        return 1;
    CHECK(select_place_labels(*stacked, stacked->label_candidates(), *view, picked) == 20);
    CHECK(picked.front().source == 0 && picked.back().source == kMaxLabelCandidates - 1);

    // A selected city that loses its name to the limit keeps its dot and pointer.
    std::uint32_t unnamed = 0;
    while (std::find(want.begin(), want.end(), unnamed) != want.end() ||
           !label_point(*view, dense_labels[unnamed].anchor))
        ++unnamed;
    const auto scene = PlaceScene::create(*forward);
    auto fb = Framebuffer::create(480, 440);
    CHECK(scene && fb);
    if (scene && fb) {
        fb->clear(0);
        CHECK(scene->draw_pointer(*fb, *view, unnamed, rgb565(255, 90, 0)));
        std::vector<PlacedLabel> boxes;
        scene->dot_boxes(*view, boxes, unnamed);
        CHECK(!boxes.empty() && boxes.back().candidate == unnamed);
    }
    return TEST_MAIN_RESULT();
}
