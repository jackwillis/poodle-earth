// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// Find and Index (#393): matching over the installed packs, the row and no-match text, the anchor,
// and FindChosen through update() and the trace format.
#include "check.hpp"
#include "globe/app.hpp"
#include "globe/find.hpp"
#include "globe/trace.hpp"
#include "globe/trackball.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <set>
#include <string>
#include <vector>
using namespace globe;

namespace {

std::vector<std::uint8_t> read(const std::string& path) {
    std::vector<std::uint8_t> b;
    std::FILE* f = std::fopen(path.c_str(), "rb");
    CHECK(f);
    if (!f)
        return b;
    int c;
    while ((c = std::fgetc(f)) != EOF)
        b.push_back(static_cast<std::uint8_t>(c));
    std::fclose(f);
    return b;
}

std::string lower(std::string_view s) {
    std::string out(s);
    for (auto& c : out)
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
    return out;
}

struct Catalog {
    const Countries* countries;
    const Places* places;
    std::string_view name(Selection s) const {
        return s.kind == Selection::Kind::Country ? countries->name(s.index)
                                                  : places->name(s.index);
    }
    std::vector<Selection> find(std::string_view q, FindFilter f = FindFilter::All,
                                std::size_t capacity = 0) const {
        std::vector<Selection> out(capacity ? capacity : find_capacity(countries, places));
        out.resize(find_places(q, f, countries, places, out));
        return out;
    }
};

bool is_country(Selection s) {
    return s.kind == Selection::Kind::Country;
}

// An independent oracle for the order, written from the documented rule with std::string:
// 0 exact, 1 name prefix, 2 a word (after space, hyphen, parenthesis, apostrophe or full stop)
// starting with the query, 3 any other substring.
int oracle_rank(const std::string& name, const std::string& query) {
    const auto n = lower(name), q = lower(query);
    if (q.empty() || n == q)
        return 0;
    if (n.rfind(q, 0) == 0)
        return 1;
    int best = 4;
    for (auto at = n.find(q, 1); at != std::string::npos; at = n.find(q, at + 1)) {
        const char before = n[at - 1];
        if (before == ' ' || before == '-' || before == '(' || before == '\'' || before == '.')
            return 2;
        best = 3;
    }
    return best;
}

} // namespace

int main(int argc, char** argv) {
    const std::string root = argc > 1 ? argv[1] : ".";
    const auto cbytes = read(root + "/data/countries.gpol");
    const auto pbytes = read(root + "/data/cities.gplc");
    const auto countries = Countries::parse(cbytes.data(), cbytes.size());
    const auto places = Places::parse(pbytes.data(), pbytes.size());
    CHECK(countries && places);
    if (!countries || !places)
        return 1;
    const Catalog cat{&*countries, &*places};
    CHECK(find_capacity(cat.countries, cat.places) == 177u + 384u);

    // The index: an empty (or blank) query lists every place once, alphabetically.
    {
        const auto all = cat.find("");
        CHECK(all.size() == 561);
        std::set<std::pair<int, std::uint32_t>> seen;
        for (std::size_t i = 0; i < all.size(); ++i) {
            seen.insert({static_cast<int>(all[i].kind), all[i].index});
            if (i > 0)
                CHECK(lower(cat.name(all[i - 1])) <= lower(cat.name(all[i])));
        }
        CHECK(seen.size() == 561);
        CHECK(cat.find("   ") == all);
        CHECK(cat.find("", FindFilter::Countries).size() == 177);
        CHECK(cat.find("", FindFilter::Cities).size() == 384);
        // A few of the reviewed additions (#429), and Hyderabad, which stays one city.
        for (const char* name : {"Paris", "Delhi", "Hong Kong", "Ulaanbaatar", "Hyderabad"}) {
            const auto found = cat.find(name, FindFilter::Cities);
            CHECK(!found.empty() && cat.name(found[0]) == name);
            CHECK(found.size() < 2 || cat.name(found[1]) != name);
        }
    }

    // Every installed name finds itself first, whatever its case. Three capitals come second to
    // another place of the same name: two to their country and San Jose to the city in California
    // (#151).
    {
        std::set<std::string> seconds;
        for (const auto& s : cat.find("")) {
            const auto name = cat.name(s);
            const auto upper_hits = cat.find(lower(name));
            if (upper_hits.empty() || !(upper_hits[0] == s)) {
                CHECK(upper_hits.size() == 2 && upper_hits[1] == s);
                seconds.insert(std::string(name));
            }
        }
        const std::set<std::string> expected{"Djibouti", "Luxembourg", "San Jose"};
        CHECK(seconds == expected);
    }

    // Groups: exact, then name prefix, then word prefix, then substring.
    {
        const auto mexico = cat.find("mexico");
        CHECK(mexico.size() >= 2);
        CHECK(is_country(mexico[0]) && cat.name(mexico[0]) == "Mexico");
        CHECK(!is_country(mexico[1]) && cat.name(mexico[1]) == "Mexico City");
        for (const char* q : {"Panama", "Kuwait", "Benin"}) {
            const auto hits = cat.find(q);
            CHECK(hits.size() >= 2 && is_country(hits[0]) && cat.name(hits[0]) == q);
            CHECK(!is_country(hits[1]) && cat.name(hits[1]) == std::string(q) + " City");
        }
        const auto tanz = cat.find("Tanz"); // the display name since #282, not the long source name
        CHECK(tanz.size() == 1 && cat.name(tanz[0]) == "Tanzania");
        const auto herz = cat.find("Herz"); // a word prefix inside a country's name
        CHECK(herz.size() == 1 && cat.name(herz[0]) == "Bosnia and Herzegovina");
        const auto congo = cat.find("congo");
        CHECK(congo.size() >= 2);
        for (const auto& s : congo)
            CHECK(lower(cat.name(s)).find("congo") != std::string::npos);
        // The whole order against the oracle, for every one- and two-letter query that matches
        // and some words: all four groups occur, so a group merged into another shows.
        std::vector<std::string> queries{"city", "san",  "new",  "island", "republic", "an",   "of",
                                         "Chad", "Peru", "Lima", "Niger",  "Guinea",   "Sudan"};
        for (char a = 'a'; a <= 'z'; ++a) {
            queries.push_back(std::string(1, a));
            for (char b = 'a'; b <= 'z'; ++b)
                queries.push_back(std::string{a, b});
        }
        std::array<std::size_t, 4> group_seen{};
        std::size_t compared = 0, wrong = 0;
        for (const auto& q : queries) {
            std::vector<std::pair<int, Selection>> want;
            for (const auto& s : cat.find("")) {
                const int r = oracle_rank(std::string(cat.name(s)), q);
                if (r < 4)
                    want.push_back({r, s});
            }
            std::stable_sort(want.begin(), want.end(),
                             [](const auto& x, const auto& y) { return x.first < y.first; });
            const auto got = cat.find(q);
            wrong += got.size() == want.size() ? 0 : 1;
            for (std::size_t i = 0; i < std::min(got.size(), want.size()); ++i) {
                ++compared;
                wrong += got[i] == want[i].second ? 0 : 1;
            }
            for (const auto& w : want)
                ++group_seen[static_cast<std::size_t>(w.first)];
        }
        CHECK(wrong == 0);
        std::printf("find: order compared at %zu positions over %zu queries\n", compared,
                    queries.size());
        CHECK(compared > 5000);
        for (const auto seen : group_seen)
            CHECK(seen > 0);
        CHECK(cat.find("  Mexico  ") == mexico);
        CHECK(cat.find("MEXICO") == mexico);
    }

    // Filters and absent names.
    {
        for (const auto& s : cat.find("an", FindFilter::Countries))
            CHECK(is_country(s));
        for (const auto& s : cat.find("an", FindFilter::Cities))
            CHECK(!is_country(s));
        CHECK(cat.find("Madison").empty()); // not in the shipped city pack (#378)
        CHECK(cat.find("Mexico City", FindFilter::Countries).empty());
        CHECK(cat.find(std::string(200, 'a')).empty()); // longer than any name, and cut to 64
        std::array<char, 160> buf{};
        CHECK(find_none_text("  Madison ", cat.countries, cat.places, buf) ==
              "Nothing in this atlas is called \"Madison\". It has 177 countries and territories "
              "and 384 cities.");
    }

    // A small `out` keeps the best matches, in the same order as a full one.
    {
        for (const char* q : {"", "a", "an", "city", "mexico", "zz"}) {
            const auto full = cat.find(q);
            for (const std::size_t cap : {1u, 5u, 40u}) {
                const auto part = cat.find(q, FindFilter::All, cap);
                CHECK(part.size() == std::min<std::size_t>(cap, full.size()));
                for (std::size_t i = 0; i < part.size(); ++i)
                    CHECK(part[i] == full[i]);
            }
        }
        std::vector<Selection> none;
        CHECK(find_places("a", FindFilter::All, cat.countries, cat.places, none) == 0);
        std::vector<Selection> out(4);
        CHECK(find_places("", FindFilter::All, nullptr, nullptr, out) == 0);
        CHECK(find_places("", FindFilter::All, cat.countries, nullptr, out) == 4);
    }

    // Row text: countries say what they are; cities give coordinates, not a country.
    {
        std::array<char, 96> buf{};
        const auto mexico = cat.find("mexico");
        CHECK(find_row_text(mexico[0], cat.countries, cat.places, buf) ==
              "Mexico - country or territory");
        const auto p = cat.places->point(mexico[1].index);
        char want[96];
        std::snprintf(want, sizeof want, "Mexico City - city, %.1f %c, %.1f %c",
                      std::fabs(p.lat_deg), p.lat_deg < 0 ? 'S' : 'N', std::fabs(p.lon_deg),
                      p.lon_deg < 0 ? 'W' : 'E');
        CHECK(find_row_text(mexico[1], cat.countries, cat.places, buf) == want);
        std::array<char, 8> small{};
        CHECK(find_row_text(mexico[1], cat.countries, cat.places, small) == "Mexico C");
        CHECK(find_row_text(Selection{}, cat.countries, cat.places, buf) == " - ");
    }

    // Anchors: the reviewed label point of a country, the point of a city.
    {
        const auto mexico = cat.find("mexico");
        const auto anchor = find_anchor(mexico[0], cat.countries, cat.places);
        const auto label = cat.countries->label_anchor(mexico[0].index);
        CHECK(label && anchor.lat_deg == label->lat_deg && anchor.lon_deg == label->lon_deg);
        CHECK(anchor.lat_deg > 14 && anchor.lat_deg < 33 && anchor.lon_deg > -118 &&
              anchor.lon_deg < -86); // inside Mexico's bounding box
        const auto city = find_anchor(mexico[1], cat.countries, cat.places);
        const auto point = cat.places->point(mexico[1].index);
        CHECK(city.lat_deg == point.lat_deg && city.lon_deg == point.lon_deg);
        CHECK(!cat.countries->label_anchor(177));
        std::size_t anchored = 0;
        for (std::uint32_t i = 0; i < cat.countries->count(); ++i)
            anchored += cat.countries->label_anchor(i) ? 1 : 0;
        CHECK(anchored == 177); // the installed edition has a reviewed anchor for every country
    }

    // FindChosen: select, centre north-up at the same zoom, new generation; no Back history.
    {
        Model m = initial_model(640, 480);
        const auto radius = m.camera.radius_px;
        const auto generation = m.generation;
        const auto city = cat.find("Mexico City")[0];
        const auto anchor = find_anchor(city, cat.countries, cat.places);
        const auto fx = update(m, FindChosen{100, city, anchor});
        CHECK(m.selection == city);
        CHECK(fx.redraw && m.generation == generation + 1);
        CHECK(m.camera.radius_px == radius);
        const auto c = center_of(m.camera);
        CHECK(std::fabs(c.lat_deg - anchor.lat_deg) < 1e-9);
        CHECK(std::fabs(c.lon_deg - anchor.lon_deg) < 1e-9);
        CHECK(m.stage == QualityStage::Moving); // the new view settles and refines as usual
        // Choosing it again moves nothing: a selection only.
        const auto again = update(m, FindChosen{200, city, anchor});
        CHECK(!again.redraw && m.generation == generation + 1);
        // A bad anchor only selects.
        const auto country = cat.find("Mexico")[0];
        const auto before = m.camera;
        update(m, FindChosen{300, country, {NAN, 0.0}});
        CHECK(m.selection == country && same_orientation(m.camera, before));
        update(m, FindChosen{310, country, {95.0, 0.0}});
        CHECK(same_orientation(m.camera, before));
        // Nothing clears the selection and moves nothing.
        update(m, FindChosen{320, Selection{}, anchor});
        CHECK(m.selection == Selection{} && same_orientation(m.camera, before));
    }

    // FindList: typing narrows, erasing widens, the filter cycles, the highlight stays in range
    // and in view, and a new query starts from its best match.
    {
        std::vector<Selection> storage(find_capacity(cat.countries, cat.places));
        FindList list(cat.countries, cat.places, storage);
        CHECK(list.results().size() == 561 && list.highlighted() == 0);
        CHECK(list.current() && *list.current() == cat.find("")[0]);
        CHECK(list.type('m') && list.type('e') && list.type('x'));
        CHECK(list.query() == "mex");
        CHECK(list.results().size() == cat.find("mex").size());
        CHECK(cat.name(*list.current()) == "Mexico");
        list.move(1);
        CHECK(cat.name(*list.current()) == "Mexico City");
        list.move(100);
        CHECK(list.highlighted() == list.results().size() - 1);
        list.move(-100);
        CHECK(list.highlighted() == 0);
        CHECK(!list.type('\n') && !list.type('\x7f') && list.query() == "mex");
        list.next_filter();
        CHECK(list.filter() == FindFilter::Countries);
        for (const auto& s : list.results())
            CHECK(is_country(s));
        list.next_filter();
        CHECK(list.filter() == FindFilter::Cities && cat.name(*list.current()) == "Mexico City");
        list.next_filter();
        CHECK(list.filter() == FindFilter::All);
        CHECK(list.erase() && list.query() == "me" && list.results().size() >= 2);
        CHECK(list.clear() && list.query().empty() && list.results().size() == 561);
        CHECK(!list.erase() && !list.clear());
        for (char c : std::string("madison"))
            list.type(c);
        CHECK(list.results().empty() && !list.current());
        list.move(1); // nothing to move over
        CHECK(list.top(10) == 0 && list.highlighted() == 0);
        std::size_t typed = 0;
        list.clear();
        for (int i = 0; i < 100; ++i)
            typed += list.type('a') ? 1 : 0;
        CHECK(typed == kFindQueryMax && list.query().size() == kFindQueryMax);

        // Scrolling a 10-row list: the highlight stays drawn, the top stays in range.
        list.clear();
        CHECK(list.top(10) == 0);
        list.move(15);
        CHECK(list.top(10) == 6); // highlight 15 is the last drawn row
        list.move(-12);
        CHECK(list.top(10) == 3); // highlight 3 is the first drawn row
        list.scroll(100, 10);
        CHECK(list.top(10) == 103 && list.highlighted() == 103);
        list.scroll(1000, 10);
        CHECK(list.top(10) == 551 && list.highlighted() >= 551);
        list.scroll(-1000, 10);
        CHECK(list.top(10) == 0 && list.highlighted() <= 9);
        list.highlight(560);
        CHECK(list.top(10) == 551);
        list.highlight(1000); // out of range: ignored
        CHECK(list.highlighted() == 560);
    }

    // The trace form round-trips exactly; malformed lines are rejected.
    {
        const FindChosen msg{1234, {Selection::Kind::Place, 41}, {19.4326077, -99.133208}};
        char buf[kTraceMaxLine + 1];
        const auto n = format_message(Msg{msg}, buf, sizeof buf);
        CHECK(n > 0);
        const auto parsed = parse_message(std::string_view(buf, n));
        CHECK(parsed && std::holds_alternative<FindChosen>(*parsed));
        if (parsed && std::holds_alternative<FindChosen>(*parsed)) {
            const auto& back = std::get<FindChosen>(*parsed);
            CHECK(back.time_ms == msg.time_ms && back.selection == msg.selection);
            CHECK(back.anchor.lat_deg == msg.anchor.lat_deg);
            CHECK(back.anchor.lon_deg == msg.anchor.lon_deg);
        }
        CHECK(parse_message("found 10 country 3 12.5 -40"));
        CHECK(!parse_message("found 10 nothing 3 12.5 -40"));
        CHECK(!parse_message("found 10 place 3 12.5"));
        CHECK(!parse_message("found 10 place x 12.5 -40"));
        CHECK(!parse_message("found 10 place 4294967296 12.5 -40"));
        CHECK(format_message(Msg{FindChosen{1, Selection{}, {0, 0}}}, buf, sizeof buf) == 0);
    }

    std::printf("find: %d failures\n", test::failures());
    return test::failures() ? 1 : 0;
}
