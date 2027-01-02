// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
#pragma once
#include "globe/geometry.hpp"
#include "globe/label_layout.hpp"
#include "globe/strings.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>
namespace globe {
struct InfoCard {
    std::string_view title;
    std::array<std::string_view, 24> lines{};
    unsigned line_count = 0;
};
// Storage for the card lines a card function composes (a region, a coordinate). The caller owns
// it, and a card's lines that point into it stay valid until the next card is made with it.
struct CardLines {
    char text[2][64] = {};
};
// Reviewed facts for one country row, from the table that build_countries.py --facts generates
// out of data/country-facts-review.json. The text is compiled in, so it outlives any pack. An
// empty field is not shown.
struct CountryFacts {
    std::string_view region; // Natural Earth SUBREGION for the whole record
};
struct CountryRecord {
    std::uint32_t first, count;
};
struct CountryRing {
    std::uint32_t first, count, hole, parent;
};
// Zero-copy immutable view. The input bytes must outlive this view and its scene.
class Countries {
  public:
    static std::optional<Countries> parse(const std::uint8_t* bytes, std::size_t size);
    std::uint32_t count() const { return count_; }
    std::uint32_t point_count() const { return points_; }
    // One candidate per country, in record order, with its reviewed map names (ordinary, then the
    // shorter forms) from data/country-map-names.json. Elsewhere a country goes by name(). Empty
    // when the pack is not the edition the anchors were made for.
    std::vector<LabelCandidate> label_candidates() const;
    // Reviewed facts for `id`, only when this pack is the edition they were reviewed against (same
    // row count and CRC). Any other pack, or a row nobody reviewed, has none.
    std::optional<CountryFacts> facts(std::uint32_t id) const;
    CountryRecord country(std::uint32_t id) const;
    CountryRing ring(std::uint32_t id) const;
    LatLon point(std::uint32_t id) const;
    std::string_view name(std::uint32_t id) const;
    // The reviewed label point of country `id`, the one label_candidates() uses. Empty when the
    // pack is not the edition the anchors were made for, or `id` is out of range.
    std::optional<LatLon> label_anchor(std::uint32_t id) const;

  private:
    const std::uint8_t* data_ = nullptr;
    std::uint32_t count_ = 0, rings_ = 0, points_ = 0;
    std::size_t ring_offset_ = 0, point_offset_ = 0, text_offset_ = 0;
};
class CountryScene {
  public:
    static std::optional<CountryScene> create(Countries data);
    std::optional<std::uint32_t> pick(LatLon point) const;
    // Whether the unit vector `point` lies on country `id`, which must be less than count().
    bool covers(std::uint32_t id, Vec3 point) const;

  private:
    int contains(CountryRing ring, Vec3 point) const; // -1 boundary, 0 outside, 1 inside
    Countries data_;
    std::vector<Vec3> points_;
    // A cap around each country's outline: nothing outside it can be on the country.
    struct Cap {
        Vec3 centre{};
        double nearest = -1; // the least dot product with `centre`; -1 rules nothing out
    };
    std::vector<Cap> caps_;
};
// The selected country's card: its reviewed facts, if any, then the source note. Composed lines
// are written into `storage`.
InfoCard country_card(const Countries& countries, std::uint32_t id, CardLines& storage);
// The blank state of the information window: shown at start and when a click clears the selection.
inline InfoCard nothing_selected_card() {
    InfoCard card;
    card.title = tr(Str::Selection);
    card.lines[0] = tr(Str::NothingSelected);
    card.line_count = 1;
    return card;
}
} // namespace globe
