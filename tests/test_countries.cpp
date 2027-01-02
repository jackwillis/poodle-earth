// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
#include "check.hpp"
#include "globe/bytes.hpp"
#include "globe/countries.hpp"
#include "globe/crc32.hpp"
#include "globe/places.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>
using namespace globe;
namespace {
bool has_line(const InfoCard& card, std::string_view text) {
    for (unsigned i = 0; i < card.line_count; ++i)
        if (card.lines[i] == text)
            return true;
    return false;
}
bool mentions(const InfoCard& card, std::string_view text) {
    for (unsigned i = 0; i < card.line_count; ++i)
        if (card.lines[i].find(text) != std::string_view::npos)
            return true;
    return false;
}
// Today's country card, which every row without reviewed facts keeps.
bool source_note_only(const InfoCard& card) {
    static constexpr std::string_view lines[] = {"Country or territory",
                                                 "Natural Earth 1:110m / 5.1.1",
                                                 "Public domain geographic data",
                                                 "Generalized boundaries; islands omitted.",
                                                 "Names and disputed areas follow",
                                                 "Natural Earth's source records.",
                                                 "naturalearthdata.com"};
    if (card.line_count != std::size(lines))
        return false;
    for (unsigned i = 0; i < card.line_count; ++i)
        if (card.lines[i] != lines[i])
            return false;
    return true;
}
std::optional<std::uint32_t> row_named(const Countries& data, std::string_view name) {
    for (std::uint32_t i = 0; i < data.count(); ++i)
        if (data.name(i) == name)
            return i;
    return std::nullopt;
}
} // namespace
std::vector<std::uint8_t> read(const std::string& path) {
    auto* f = std::fopen(path.c_str(), "rb");
    if (!f)
        return {};
    std::fseek(f, 0, SEEK_END);
    auto n = std::ftell(f);
    std::rewind(f);
    std::vector<std::uint8_t> b(static_cast<std::size_t>(n));
    const auto got = std::fread(b.data(), 1, b.size(), f);
    std::fclose(f);
    CHECK(got == b.size());
    return b;
}
int main(int argc, char** argv) {
    std::string root = argc > 1 ? argv[1] : ".";
    auto bytes = read(root + "/tests/data/countries.gpol");
    auto data = Countries::parse(bytes.data(), bytes.size());
    CHECK(data);
    if (!data)
        return 1;
    CHECK(data->label_candidates().empty());
    auto scene = CountryScene::create(*data);
    CHECK(scene);
    if (!scene)
        return 1;
    auto pick = [&](double lat, double lon) { return scene->pick({lat, lon}); };
    CHECK(pick(0, 175) == 0);
    CHECK(pick(0, -175) == 0);
    CHECK(!pick(0, 0));
    CHECK(scene->covers(0, to_unit_vector({0, 175})) &&
          !scene->covers(1, to_unit_vector({0, 175})));
    CHECK(pick(88, 0) == 1);
    CHECK(pick(88, 179) == 1);
    CHECK(!pick(-88, 0));
    CHECK(pick(0, 25) == 2);
    CHECK(!pick(0, 30));
    CHECK(!pick(0, 32));
    CHECK(pick(0, 20) == 2); // outer edge included; hole boundary excluded
    // A corner of an exterior is in it, a corner of a hole is not.
    CHECK(pick(-10, 170) == 0);
    CHECK(pick(80, 45) == 1);
    CHECK(!pick(3, 28));
    CHECK(!pick(NAN, 0));
    CardLines storage;
    const auto card = country_card(*data, 2, storage);
    CHECK(card.title == "Hole country" && card.line_count > 0);
    CHECK(country_card(*data, 99, storage).title.empty());
    // Row 2 is Western Sahara in the reviewed edition. This pack is another edition (3 rows, its
    // own CRC), so its row 2 has no facts and keeps the source-note card.
    CHECK(!data->facts(2));
    CHECK(source_note_only(card));
    for (std::size_t n = 0; n < bytes.size(); ++n)
        CHECK(!Countries::parse(bytes.data(), n));
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        auto b = bytes;
        b[i] ^= 1;
        CHECK(!Countries::parse(b.data(), b.size()));
    }
    auto broken = bytes;
    store_le32(broken.data() + 8, 4097);
    store_le32(broken.data() + 28,
               crc32_extend(crc32(broken.data(), 28), broken.data() + 32, broken.size() - 32));
    CHECK(!Countries::parse(broken.data(), broken.size()));
    auto reject = [&](std::size_t at, std::uint32_t value) {
        auto b = bytes;
        store_le32(b.data() + at, value);
        store_le32(b.data() + 28, crc32_extend(crc32(b.data(), 28), b.data() + 32, b.size() - 32));
        CHECK(!Countries::parse(b.data(), b.size()));
    };
    reject(32, 1);  // country ring partition
    reject(44, 96); // name limit
    const std::size_t rings = 32 + 3 * 16;
    reject(rings, 1);                  // point partition
    reject(rings + 4, 2);              // short ring
    reject(rings + 8, 2);              // unknown hole flag
    reject(rings + 12, 1);             // exterior must parent itself
    reject(rings + 3 * 16 + 12, 3);    // hole cannot parent itself
    reject(rings + 4 * 16, 180000001); // out-of-range coordinate
    auto trailing = bytes;
    trailing.push_back(0);
    store_le32(trailing.data() + 28, crc32_extend(crc32(trailing.data(), 28), trailing.data() + 32,
                                                  trailing.size() - 32));
    CHECK(!Countries::parse(trailing.data(), trailing.size()));
    auto realbytes = read(root + "/data/countries.gpol");
    auto real = Countries::parse(realbytes.data(), realbytes.size());
    CHECK(real);
    if (real) {
        // Reviewed rows (data/country-facts-review.json) show their Natural Earth region, right
        // after the kind line and before the source note.
        const struct {
            const char* name;
            std::uint32_t row;
            const char* region;
        } reviewed[] = {{"Western Sahara", 2, "Region: Northern Africa"},
                        {"United States of America", 4, "Region: Northern America"},
                        {"France", 43, "Region: Western Europe"},
                        {"North Korea", 95, "Region: Eastern Asia"},
                        {"Switzerland", 127, "Region: Western Europe"}};
        for (const auto& r : reviewed) {
            CHECK(real->name(r.row) == r.name);
            const auto c = country_card(*real, r.row, storage);
            CHECK(c.title == r.name && c.line_count == 8);
            CHECK(c.lines[0] == "Country or territory" && c.lines[1] == r.region);
            CHECK(c.lines[2] == "Natural Earth 1:110m / 5.1.1");
            CHECK(!mentions(c, "opulation") && !mentions(c, "apital"));
        }
        // A row nobody reviewed keeps today's card exactly.
        for (auto name : {"Morocco", "Germany", "Canada"}) {
            const auto row = row_named(*real, name);
            CHECK(row && !real->facts(*row));
            if (row)
                CHECK(source_note_only(country_card(*real, *row, storage)));
        }
        CHECK(!real->facts(real->count()));
        // A reviewed country with no shipped city inside it still gets a useful card: no city in
        // data/cities.gplc falls inside Western Sahara. Switzerland has had Bern since #151.
        auto citybytes = read(root + "/data/cities.gplc");
        const auto cities = Places::parse(citybytes.data(), citybytes.size());
        auto map = CountryScene::create(*real);
        CHECK(cities && map);
        if (cities && map) {
            std::uint32_t in_us = 0, in_switzerland = 0;
            for (std::uint32_t i = 0; i < cities->count(); ++i) {
                const auto at = map->pick(cities->point(i));
                CHECK(!at || *at != 2);
                in_us += at && *at == 4;
                in_switzerland += at && *at == 127;
            }
            CHECK(in_us > 0); // the check above can see cities at all
            CHECK(in_switzerland == 1);
            CHECK(has_line(country_card(*real, 127, storage), "Region: Western Europe"));
        }
        // Composed lines live in the caller's storage, so a later card does not change them.
        CardLines swiss_lines, korea_lines;
        const auto swiss = country_card(*real, 127, swiss_lines);
        const auto korea = country_card(*real, 95, korea_lines);
        CHECK(swiss.lines[1] == "Region: Western Europe" &&
              korea.lines[1] == "Region: Eastern Asia");
        auto world = CountryScene::create(*real);
        CHECK(world);
        const auto labels = real->label_candidates();
        CHECK(labels.size() == real->count());
        // Reviewed map names (data/country-map-names.json) replace the pack's on the map only.
        CHECK(real->name(4) == "United States of America" && labels[4].text == "United States");
        CHECK(labels[4].shorter.size() == 1 && label_form(labels[4], 1) == "USA" &&
              label_form(labels[4], 2).empty());
        CHECK(labels[4].leading && labels[43].text == "France" && labels[43].shorter.empty());
        CHECK(!labels[128].leading); // Luxembourg
        for (const auto& label : labels)
            for (std::size_t form = 1; form <= label.shorter.size(); ++form)
                CHECK(label_form(label, form).size() < label_form(label, form - 1).size());
        if (world) {
            for (auto name : {"Fiji", "Indonesia", "New Zealand", "Vietnam", "Croatia",
                              "Philippines", "Trinidad and Tobago", "Equatorial Guinea"}) {
                const LabelCandidate* label = nullptr;
                for (const auto& candidate : labels)
                    if (candidate.text == name)
                        label = &candidate;
                CHECK(label);
                if (label) {
                    const auto id = world->pick(from_unit_vector(label->anchor));
                    CHECK(id && real->name(*id) == name);
                }
            }
        }
        if (world)
            for (auto query : {LatLon{38, -97}, LatLon{48, 2}, LatLon{-89, 0}, LatLon{60, 100}}) {
                auto id = world->pick(query);
                CHECK(id);
                if (id)
                    std::printf("%s\n", std::string(real->name(*id)).c_str());
            }
        const Camera view{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, 240, 240, 220, 480, 480};
        const auto metrics = [](void*, std::string_view text,
                                LabelRole) -> std::optional<LabelMetrics> {
            return LabelMetrics{0, static_cast<int>(text.size()) * 5, 8, 2};
        };
        std::array<PlacedLabel, kMaxPlacedLabels> first{}, repeated{};
        const auto count = place_labels(view, labels, metrics, nullptr, first);
        CHECK(count > 0 && count <= first.size());
        CHECK(place_labels(view, labels, metrics, nullptr, repeated) == count);
        CHECK(first == repeated);
        // Names run out of room, never out of slots: no view fills the output, and Libya is named
        // over its own empty desert when the globe is centred on Chad (a cap of 32 left it out).
        for (const auto [width, height] : {std::pair{640, 480}, {1024, 768}, {1600, 1200}})
            for (const double size : {0.42, 0.6, 0.85, 1.2})
                for (int lat = -45; lat <= 60; lat += 15)
                    for (int lon = -180; lon < 180; lon += 30) {
                        const auto camera =
                            make_camera({{static_cast<double>(lat), static_cast<double>(lon)},
                                         0,
                                         size * height,
                                         width,
                                         height});
                        CHECK(camera && place_labels(*camera, labels, metrics, nullptr, first) <
                                            kMaxPlacedLabels);
                    }
        for (const double radius : {250.0, 360.0, 460.0}) {
            const auto chad = make_camera({{15, 18.7}, 0, radius, 800, 600});
            const auto named = chad ? place_labels(*chad, labels, metrics, nullptr, first) : 0;
            CHECK(std::any_of(
                first.begin(), first.begin() + static_cast<std::ptrdiff_t>(named),
                [&](const PlacedLabel& label) { return labels[label.candidate].text == "Libya"; }));
        }
        // A valid same-count edition with different text must not use the generated anchors.
        realbytes.back() = realbytes.back() == 'X' ? 'Y' : 'X';
        CHECK(!Countries::parse(realbytes.data(), realbytes.size()));
        store_le32(realbytes.data() + 28,
                   crc32_extend(crc32(realbytes.data(), 28), realbytes.data() + 32,
                                realbytes.size() - 32));
        const auto alternate = Countries::parse(realbytes.data(), realbytes.size());
        CHECK(alternate && alternate->label_candidates().empty());
        // The same edition check guards the facts: a same-count pack with another CRC shows no
        // region on a row that was reviewed for the shipped pack.
        if (alternate) {
            CHECK(!alternate->facts(127));
            CHECK(source_note_only(country_card(*alternate, 127, storage)));
        }
    }
    return TEST_MAIN_RESULT();
}
