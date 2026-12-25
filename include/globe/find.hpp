// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// Find and Index over the installed country and city catalogs (#393, first slice). Matching and
// the row text are portable; the native front ends own the window, the field and the list.
//
// Interim behaviour, recorded in docs/design/find-index.md: choosing a result sends FindChosen,
// which selects the place and turns the globe to centre it at the current zoom, without a Back
// history. Draft ADR 0005 calls that a navigation (it moves the camera); when ADR 0005's history
// lands, FindChosen becomes NavigateRequested and Back covers it.
#pragma once
#include "globe/app.hpp"
#include "globe/countries.hpp"
#include "globe/places.hpp"
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
namespace globe {

// Writes the places matching `query` into `out`, best first, and returns how many were written
// (at most out.size()). Matching ignores ASCII case and leading and trailing spaces. Order: the
// exact name, then names starting with the query, then names with a word starting with it, then
// names containing it; alphabetical within each group, countries before cities on equal names.
// An empty query matches every place, alphabetically: the index. When more places match than
// `out` holds, the best ones are kept. Either catalog may be null. No allocation.
std::size_t find_places(std::string_view query, FindFilter filter, const Countries* countries,
                        const Places* places, std::span<Selection> out);

// How many results find_places can return for these catalogs: an `out` this large never cuts.
std::size_t find_capacity(const Countries* countries, const Places* places);

// One row of the list, written into `out` and returned as a view of it (cut to fit):
//   "Mexico - country or territory"
//   "Mexico City - city, 19.4 N, 99.1 W"
// Cities show coordinates, not a country: a city-to-country link is not reviewed data (#356).
std::string_view find_row_text(Selection selection, const Countries* countries,
                               const Places* places, std::span<char> out);

// The no-match message, written into `out`:
//   Nothing in this atlas is called "Madison". It has 177 countries and territories and 302
//   cities.
std::string_view find_none_text(std::string_view query, const Countries* countries,
                                const Places* places, std::span<char> out);

// The Find window's state, the same on every front end: the query, the filter, the matching
// results and the highlighted row. The front end draws it and turns its events into these calls.
// The result storage belongs to the caller and is filled on each change; give it
// find_capacity() entries so nothing is cut. No allocation.
class FindList {
  public:
    FindList(const Countries* countries, const Places* places, std::span<Selection> storage);
    // Appends a printable ASCII character (space to '~'); anything else, or a full query, is
    // ignored. Returns whether the query changed.
    bool type(char c);
    bool erase(); // the last character
    bool clear(); // the whole query
    void set_filter(FindFilter filter);
    void next_filter(); // All, Countries, Cities, All, ...
    // Moves the highlight by `rows` (negative is up), stopping at the first and last result.
    void move(int rows);
    void highlight(std::size_t row);
    std::string_view query() const { return {query_, length_}; }
    FindFilter filter() const { return filter_; }
    std::span<const Selection> results() const { return storage_.first(count_); }
    std::size_t highlighted() const { return highlighted_; }
    // The Model's session decides the text, the filter and the highlight; this list is then only
    // the results derived from it. Searches when the text or filter differs from the last search,
    // and returns whether it did. A front end uses either this or the editing calls above.
    bool follow(const FindSession& session);
    // What to send when the reader moves to a row, or by `rows` from the highlighted one. Nothing
    // when there is no such result.
    std::optional<HighlightFound> to_row(std::size_t row) const;
    std::optional<HighlightFound> by_rows(int rows) const;
    // What to send when the reader chooses the highlighted result.
    std::optional<FindChosen> choose(std::uint64_t time_ms) const;
    // The highlighted result, or nothing when there are no results.
    std::optional<Selection> current() const;
    // The first row to draw in a list `rows` high so the highlight stays in view; remembers it.
    std::size_t top(std::size_t rows);
    // Scrolls the drawn rows within the results; the highlight moves only as far as it must to
    // stay on a drawn row. `visible` is the list's height in rows.
    void scroll(int rows, std::size_t visible);

  private:
    void refresh();
    const Countries* countries_;
    const Places* places_;
    std::span<Selection> storage_;
    char query_[kFindQueryMax] = {};
    std::size_t length_ = 0, count_ = 0, highlighted_ = 0, top_ = 0;
    std::uint32_t revision_ = 0; // of the session last followed
    FindFilter filter_ = FindFilter::All;
};

// The anchor FindChosen centres on: the country's label point or the city's point.
LatLon find_anchor(Selection selection, const Countries* countries, const Places* places);

} // namespace globe
