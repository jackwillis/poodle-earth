// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
#include "globe/find.hpp"
#include "globe/strings.hpp"
#include <algorithm>
#include <cmath>
namespace globe {
namespace {

char fold(char c) {
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}
std::string_view trimmed(std::string_view s) {
    while (!s.empty() && s.front() == ' ')
        s.remove_prefix(1);
    while (!s.empty() && s.back() == ' ')
        s.remove_suffix(1);
    return s.substr(0, kFindQueryMax);
}
bool starts_with_folded(std::string_view name, std::size_t at, std::string_view query) {
    if (name.size() - at < query.size())
        return false;
    for (std::size_t i = 0; i < query.size(); ++i)
        if (fold(name[at + i]) != fold(query[i]))
            return false;
    return true;
}
bool word_start(std::string_view name, std::size_t at) {
    if (at == 0)
        return true;
    const char before = name[at - 1];
    return before == ' ' || before == '-' || before == '(' || before == '\'' || before == '.';
}
// 0 exact, 1 name prefix, 2 word prefix, 3 substring, 4 no match. An empty query is rank 0.
int rank(std::string_view name, std::string_view query) {
    if (query.empty())
        return 0;
    if (query.size() > name.size())
        return 4;
    if (starts_with_folded(name, 0, query))
        return name.size() == query.size() ? 0 : 1;
    int best = 4;
    for (std::size_t at = 1; at + query.size() <= name.size(); ++at)
        if (starts_with_folded(name, at, query)) {
            if (word_start(name, at))
                return 2;
            best = 3;
        }
    return best;
}
// Case-folded, then exact bytes, so the order is total and the same on every platform.
int compare_names(std::string_view a, std::string_view b) {
    const std::size_t n = std::min(a.size(), b.size());
    for (std::size_t i = 0; i < n; ++i)
        if (fold(a[i]) != fold(b[i]))
            return fold(a[i]) < fold(b[i]) ? -1 : 1;
    if (a.size() != b.size())
        return a.size() < b.size() ? -1 : 1;
    return a.compare(b) < 0 ? -1 : (a.compare(b) > 0 ? 1 : 0);
}

struct Ranked {
    Selection selection;
    int rank;
};
std::string_view name_of(Selection s, const Countries* countries, const Places* places) {
    if (s.kind == Selection::Kind::Country && countries)
        return countries->name(s.index);
    if (s.kind == Selection::Kind::Place && places)
        return places->name(s.index);
    return {};
}

// A fixed-capacity text writer: appends what fits, never past `out`.
struct Writer {
    std::span<char> out;
    std::size_t n = 0;
    void put(std::string_view s) {
        for (const char c : s)
            if (n < out.size())
                out[n++] = c;
    }
    void number(std::uint32_t v) {
        char digits[10];
        int k = 0;
        do {
            digits[k++] = static_cast<char>('0' + v % 10);
            v /= 10;
        } while (v != 0 && k < 10);
        while (k > 0)
            put(std::string_view(&digits[--k], 1));
    }
    // Degrees to one decimal, unsigned, then the hemisphere letter.
    void degrees(double value, char positive, char negative) {
        const double tenths = std::round(std::fabs(value) * 10.0);
        const auto t = static_cast<std::uint32_t>(std::min(tenths, 1800.0));
        number(t / 10);
        put(".");
        number(t % 10);
        put(" ");
        const char hemisphere = value < 0 && t != 0 ? negative : positive;
        put(std::string_view(&hemisphere, 1));
    }
    std::string_view view() const { return {out.data(), n}; }
};

} // namespace

std::size_t find_capacity(const Countries* countries, const Places* places) {
    return (countries ? countries->count() : 0u) + (places ? places->count() : 0u);
}

std::size_t find_places(std::string_view query, FindFilter filter, const Countries* countries,
                        const Places* places, std::span<Selection> out) {
    if (out.empty())
        return 0;
    query = trimmed(query);
    // Better means: lower rank, then name order, then countries first, then lower index.
    const auto better = [&](const Ranked& a, const Ranked& b) {
        if (a.rank != b.rank)
            return a.rank < b.rank;
        const int c = compare_names(name_of(a.selection, countries, places),
                                    name_of(b.selection, countries, places));
        if (c != 0)
            return c < 0;
        if (a.selection.kind != b.selection.kind)
            return a.selection.kind == Selection::Kind::Country;
        return a.selection.index < b.selection.index;
    };
    // The best out.size() matches are kept in `out` itself as a heap whose top is the worst kept
    // match. Ranks are recomputed when compared, so no second buffer is needed.
    const auto ranked = [&](Selection s) {
        return Ranked{s, rank(name_of(s, countries, places), query)};
    };
    const auto heap_less = [&](const Selection& a, const Selection& b) {
        return better(ranked(a), ranked(b)); // the heap's top is the worst kept match
    };
    std::size_t n = 0;
    const auto offer = [&](Selection s) {
        if (rank(name_of(s, countries, places), query) > 3)
            return;
        if (n < out.size()) {
            out[n++] = s;
            std::push_heap(out.begin(), out.begin() + static_cast<std::ptrdiff_t>(n), heap_less);
        } else if (better(ranked(s), ranked(out[0]))) {
            std::pop_heap(out.begin(), out.begin() + static_cast<std::ptrdiff_t>(n), heap_less);
            out[n - 1] = s;
            std::push_heap(out.begin(), out.begin() + static_cast<std::ptrdiff_t>(n), heap_less);
        }
    };
    if (countries && filter != FindFilter::Cities)
        for (std::uint32_t i = 0; i < countries->count(); ++i)
            offer({Selection::Kind::Country, i});
    if (places && filter != FindFilter::Countries)
        for (std::uint32_t i = 0; i < places->count(); ++i)
            offer({Selection::Kind::Place, i});
    std::sort_heap(out.begin(), out.begin() + static_cast<std::ptrdiff_t>(n), heap_less);
    return n;
}

std::string_view find_row_text(Selection selection, const Countries* countries,
                               const Places* places, std::span<char> out) {
    Writer w{out};
    w.put(name_of(selection, countries, places));
    w.put(" - ");
    if (selection.kind == Selection::Kind::Country) {
        w.put(tr(Str::FindKindCountry));
    } else if (selection.kind == Selection::Kind::Place && places) {
        w.put(tr(Str::FindKindCity));
        const LatLon p = places->point(selection.index);
        w.put(", ");
        w.degrees(p.lat_deg, 'N', 'S');
        w.put(", ");
        w.degrees(p.lon_deg, 'E', 'W');
    }
    return w.view();
}

std::string_view find_none_text(std::string_view query, const Countries* countries,
                                const Places* places, std::span<char> out) {
    Writer w{out};
    w.put(tr(Str::FindNoneBefore));
    w.put(" \"");
    w.put(trimmed(query));
    w.put("\". ");
    w.put(tr(Str::FindNoneCatalog));
    w.put(" ");
    w.number(countries ? countries->count() : 0u);
    w.put(" ");
    w.put(tr(Str::FindNoneCountries));
    w.put(" ");
    w.number(places ? places->count() : 0u);
    w.put(" ");
    w.put(tr(Str::FindNoneCities));
    return w.view();
}

FindList::FindList(const Countries* countries, const Places* places, std::span<Selection> storage)
    : countries_(countries), places_(places), storage_(storage) {
    refresh();
}
bool FindList::type(char c) {
    if (c < ' ' || c > '~' || length_ == kFindQueryMax)
        return false;
    query_[length_++] = c;
    refresh();
    return true;
}
bool FindList::erase() {
    if (length_ == 0)
        return false;
    --length_;
    refresh();
    return true;
}
bool FindList::clear() {
    if (length_ == 0)
        return false;
    length_ = 0;
    refresh();
    return true;
}
void FindList::set_filter(FindFilter filter) {
    if (filter == filter_)
        return;
    filter_ = filter;
    refresh();
}
void FindList::next_filter() {
    set_filter(filter_ == FindFilter::All         ? FindFilter::Countries
               : filter_ == FindFilter::Countries ? FindFilter::Cities
                                                  : FindFilter::All);
}
void FindList::move(int rows) {
    if (count_ == 0)
        return;
    const auto last = static_cast<std::ptrdiff_t>(count_ - 1);
    const auto at = static_cast<std::ptrdiff_t>(highlighted_) + rows;
    highlighted_ = static_cast<std::size_t>(std::clamp<std::ptrdiff_t>(at, 0, last));
}
void FindList::highlight(std::size_t row) {
    if (row < count_)
        highlighted_ = row;
}
std::optional<Selection> FindList::current() const {
    if (count_ == 0)
        return std::nullopt;
    return storage_[highlighted_];
}
std::size_t FindList::top(std::size_t rows) {
    if (rows == 0 || count_ == 0)
        return top_ = 0;
    if (highlighted_ < top_)
        top_ = highlighted_;
    else if (highlighted_ >= top_ + rows)
        top_ = highlighted_ + 1 - rows;
    top_ = std::min(top_, count_ > rows ? count_ - rows : 0);
    return top_;
}
void FindList::scroll(int rows, std::size_t visible) {
    const auto most = static_cast<std::ptrdiff_t>(count_ > visible ? count_ - visible : 0);
    const auto at = static_cast<std::ptrdiff_t>(top_) + rows;
    top_ = static_cast<std::size_t>(std::clamp<std::ptrdiff_t>(at, 0, most));
    // Keep the highlight on a drawn row, so top() does not jump back.
    if (highlighted_ < top_)
        highlighted_ = std::min(top_, count_ == 0 ? 0 : count_ - 1);
    else if (visible != 0 && highlighted_ >= top_ + visible)
        highlighted_ = top_ + visible - 1;
}
void FindList::refresh() {
    count_ = find_places(query(), filter_, countries_, places_, storage_);
    highlighted_ = 0; // a new query starts from its best match
    top_ = 0;
}

bool FindList::follow(const FindSession& session) {
    revision_ = session.revision;
    const auto text = session.text.view();
    const bool searched = text != query() || session.filter != filter_;
    if (searched) {
        std::copy(text.begin(), text.end(), query_);
        length_ = text.size();
        filter_ = session.filter;
        refresh();
    }
    const auto found = results();
    if (highlighted_ >= found.size() || found[highlighted_] != session.highlighted) {
        const auto at = std::find(found.begin(), found.end(), session.highlighted);
        highlighted_ = at != found.end() ? static_cast<std::size_t>(at - found.begin()) : 0;
    }
    return searched;
}
std::optional<HighlightFound> FindList::to_row(std::size_t row) const {
    if (row >= count_)
        return std::nullopt;
    return HighlightFound{revision_, storage_[row]};
}
std::optional<HighlightFound> FindList::by_rows(int rows) const {
    if (count_ == 0)
        return std::nullopt;
    const auto last = static_cast<std::ptrdiff_t>(count_ - 1);
    const auto at = static_cast<std::ptrdiff_t>(highlighted_) + rows;
    return to_row(static_cast<std::size_t>(std::clamp<std::ptrdiff_t>(at, 0, last)));
}
std::optional<FindChosen> FindList::choose(std::uint64_t time_ms) const {
    const auto chosen = current();
    if (!chosen)
        return std::nullopt;
    return FindChosen{time_ms, *chosen, find_anchor(*chosen, countries_, places_)};
}

LatLon find_anchor(Selection selection, const Countries* countries, const Places* places) {
    if (selection.kind == Selection::Kind::Place && places && selection.index < places->count())
        return places->point(selection.index);
    if (selection.kind == Selection::Kind::Country && countries &&
        selection.index < countries->count()) {
        if (const auto anchor = countries->label_anchor(selection.index))
            return *anchor;
        // Another edition has no reviewed anchors: its first boundary point keeps the country in
        // view (docs/design/find-index.md).
        const auto record = countries->country(selection.index);
        if (record.count != 0) {
            const auto ring = countries->ring(record.first);
            if (ring.count != 0)
                return countries->point(ring.first);
        }
    }
    return LatLon{0.0, 0.0};
}

} // namespace globe
