// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// Host experiment for #38, run by city_visibility.py: which city dots to show at each zoom. Uses
// the reader's own projection and label placer; nothing in the reader uses this file.
#include "globe/countries.hpp"
#include "globe/label_layout.hpp"
#include "globe/places.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <list>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>
using namespace globe;

namespace {
// Cities, best first, and how many of them the first class, the first two and the first three hold.
struct Order {
    std::vector<std::uint32_t> ids;
    std::size_t sizes[3] = {};
};
struct Font {
    int ascent = 0, descent = 0, advance[128] = {};
};
std::optional<LabelMetrics> measure(void* context, std::string_view text, LabelRole) {
    const auto& font = *static_cast<const Font*>(context);
    int width = 0;
    for (const char c : text)
        width += font.advance[static_cast<unsigned char>(c) & 127];
    return LabelMetrics{0, width + 1, font.ascent, font.descent + 1};
}
std::vector<std::uint8_t> read(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), {}};
}
struct City {
    Vec3 at;
    std::string country;
    bool capital = false, anchor = false;
};
struct Rule {
    const char* name;
    bool by_zoom; // only the classes that may have names at this zoom, until the closest zoom
    int apart;    // and none within this many pixels of a dot already taken; 0: no such test
};
constexpr Rule kRules[] = {{"every city", false, 0},           {"by zoom", true, 0},
                           {"by zoom, 18 px apart", true, 18}, {"by zoom, 28 px apart", true, 28},
                           {"by zoom, 40 px apart", true, 40}, {"28 px apart only", false, 28}};
struct Seen {
    std::set<std::uint32_t> dots, names;
    std::set<std::size_t> countries;
    std::vector<LabelBox> boxes; // of every name
    std::vector<std::pair<std::uint32_t, LabelBox>> marks;
    std::vector<std::uint32_t> owner; // the city of each name box, or ~0 for a country
};
struct Dot {
    std::uint32_t id;
    int x, y;
};
bool in_view(const Camera& camera, Vec3 world, int& x, int& y) {
    const auto v = to_camera_space(camera, world);
    const auto p = to_screen(camera, v);
    if (!is_front(v) || !(p.x >= 0 && p.x < camera.width && p.y >= 0 && p.y < camera.height))
        return false;
    x = static_cast<int>(std::floor(p.x + 0.5));
    y = static_cast<int>(std::floor(p.y + 0.5));
    return true;
}
void admit(const Camera& camera, const std::vector<City>& cities, const Order& order,
           const Rule& rule, std::vector<Dot>& out) {
    out.clear();
    const auto tier = max_place_tier(camera);
    const std::size_t limit =
        rule.by_zoom && tier < kLastPlaceTier ? order.sizes[tier] : order.ids.size();
    for (std::size_t i = 0; i < limit; ++i) {
        Dot dot{order.ids[i], 0, 0};
        if (!in_view(camera, cities[order.ids[i]].at, dot.x, dot.y))
            continue;
        const auto near = [&](const Dot& other) {
            const int dx = dot.x - other.x, dy = dot.y - other.y;
            return dx * dx + dy * dy < rule.apart * rule.apart;
        };
        if (rule.apart == 0 || std::none_of(out.begin(), out.end(), near))
            out.push_back(dot);
    }
}
Seen look(const Camera& camera, const std::vector<City>& cities, const Order& order,
          const std::vector<std::uint8_t>& tiers, const Rule& rule,
          const std::vector<LabelCandidate>& countries, const std::vector<LabelCandidate>& names,
          Font (&fonts)[3]) {
    Seen seen;
    std::vector<Dot> dots;
    admit(camera, cities, order, rule, dots);
    std::vector<PlacedLabel> avoid;
    for (const auto& dot : dots) {
        seen.dots.insert(dot.id);
        const LabelBox box{dot.x - 3, dot.y - 3, dot.x + 4, dot.y + 4};
        avoid.push_back({dot.id, 0, 0, box});
        seen.marks.push_back({dot.id, {dot.x - 2, dot.y - 2, dot.x + 3, dot.y + 3}});
    }
    // As the front ends do: country names, then large cities, then the rest.
    std::vector<PlacedLabel> placed(3 * kMaxPlacedLabels);
    std::size_t count = place_labels(camera, countries, measure, &fonts[0],
                                     std::span(placed).first(kMaxPlacedLabels), avoid);
    for (std::size_t i = 0; i < count; ++i) {
        seen.countries.insert(placed[i].candidate);
        seen.boxes.push_back(placed[i].box);
        seen.owner.push_back(~0U);
    }
    const auto last = max_place_tier(camera);
    for (const bool large : {true, false}) {
        std::vector<LabelCandidate> batch;
        for (const auto id : seen.dots) { // in pack order, as in the reader
            if (tiers[id] > last || (tiers[id] <= kLastLargeCityTier) != large)
                continue;
            auto name = names[id];
            name.priority = -tiers[id];
            batch.push_back(name);
        }
        batch.resize(std::min(batch.size(), kMaxLabelCandidates));
        const auto more = place_labels(camera, batch, measure, &fonts[large ? 1 : 2],
                                       std::span(placed).subspan(count, kMaxPlacedLabels),
                                       std::span(placed).first(count));
        for (std::size_t i = count; i < count + more; ++i) {
            seen.names.insert(batch[placed[i].candidate].source);
            seen.boxes.push_back(placed[i].box);
            seen.owner.push_back(batch[placed[i].candidate].source);
        }
        count += more;
    }
    return seen;
}
// Of the members that could be seen in both views, how many are in one set only, and how many in
// either.
template <class Set, class Visible>
void churn(const Set& a, const Set& b, const Visible& both, double& changed, double& all) {
    for (const auto id : a)
        if (both(id)) {
            ++all;
            changed += b.count(id) == 0;
        }
    for (const auto id : b)
        if (both(id) && a.count(id) == 0) {
            ++all;
            ++changed;
        }
}
struct Sum {
    double views = 0, dots = 0, countries = 0, names = 0, covered = 0, clusters = 0, places = 0;
    double anchors = 0, anchors_shown = 0, anchors_named = 0, capitals = 0, capitals_shown = 0;
    double dot_changed = 0, dot_all = 0, name_changed = 0, name_all = 0, land_changed = 0,
           land_all = 0, ns = 0;
};
} // namespace

int main(int argc, char** argv) {
    if (argc != 3)
        return 2;
    const std::string root = argv[1];
    const auto places_bytes = read(root + "/data/cities.gplc");
    const auto countries_bytes = read(root + "/data/countries.gpol");
    const auto places = Places::parse(places_bytes.data(), places_bytes.size());
    const auto land = Countries::parse(countries_bytes.data(), countries_bytes.size());
    if (!places || !land)
        return 1;
    auto names = places->label_candidates();
    const auto countries = land->label_candidates();
    std::vector<City> cities(places->count());
    for (std::uint32_t i = 0; i < places->count(); ++i)
        cities[i].at = to_unit_vector(places->point(i));
    Font fonts[3];
    std::map<std::string, Order> orders;
    std::vector<std::string> ranking_names;
    struct View {
        std::string group;
        double lat, lon;
    };
    std::vector<View> views;
    std::list<std::string> added; // names of cities that are not in the pack; must not move
    std::ifstream input(argv[2]);
    for (std::string line; std::getline(input, line);) {
        std::istringstream row(line);
        std::string kind, word;
        std::getline(row, kind, '\t');
        if (kind == "font") {
            int which;
            row >> which >> fonts[which].ascent >> fonts[which].descent;
            for (int c = 32; c < 127; ++c)
                row >> fonts[which].advance[c];
        } else if (kind == "city") {
            std::uint32_t id;
            int capital, anchor;
            row >> id >> capital >> anchor;
            row >> cities[id].country;
            cities[id].capital = capital != 0;
            cities[id].anchor = anchor != 0;
        } else if (kind == "extra") {
            City city;
            LatLon place{};
            row >> place.lat_deg >> place.lon_deg >> city.country;
            std::getline(row >> std::ws, word);
            city.at = to_unit_vector(place);
            city.capital = true;
            auto name = names.front();
            name.source = static_cast<std::uint32_t>(cities.size());
            name.anchor = city.at;
            name.text = added.emplace_back(word);
            names.push_back(name);
            cities.push_back(city);
        } else if (kind == "order") {
            std::getline(row, word, '\t');
            ranking_names.push_back(word);
            auto& order = orders[word];
            row >> order.sizes[0] >> order.sizes[1] >> order.sizes[2];
            for (std::uint32_t id; row >> id;)
                order.ids.push_back(id);
        } else if (kind == "view") {
            View view;
            row >> view.group >> view.lat >> view.lon;
            views.push_back(view);
        }
    }
    std::puts(
        "ranking\trule\tgroup\tsize\tzoom\tviews\tdots\tcountry_names\tcity_names\t"
        "names_over_dots\tpairs_under_18px\tcountries_with_dot\tanchors_shown\tanchors_named\t"
        "capitals_shown\tdot_churn\tcity_name_churn\tcountry_name_churn\tns");
    const int sizes[][2] = {{480, 440}, {1000, 860}};
    for (const auto& ranking : ranking_names) {
        const auto& order = orders[ranking];
        std::vector<std::uint8_t> tiers(order.ids.size());
        for (std::size_t i = 0; i < order.ids.size(); ++i)
            tiers[order.ids[i]] = static_cast<std::uint8_t>(std::count_if(
                std::begin(order.sizes), std::end(order.sizes), [i](auto n) { return i >= n; }));
        for (const auto& rule : kRules)
            for (const std::string group : {"named", "lattice"})
                for (const auto& size : sizes)
                    for (const double zoom : {0.45, 0.9, 1.8, 3.5}) {
                        Sum s;
                        for (const auto& view : views) {
                            if (view.group != group)
                                continue;
                            const double radius = zoom * std::min(size[0], size[1]);
                            const auto camera =
                                make_camera({{view.lat, view.lon}, 0, radius, size[0], size[1]});
                            // Turned so that the middle of the view moves by about eight pixels.
                            const double turn = 8 / radius * 57.29577951308232;
                            const auto turned = make_camera(
                                {{view.lat, view.lon + turn}, 0, radius, size[0], size[1]});
                            if (!camera || !turned)
                                return 1;
                            const auto a =
                                look(*camera, cities, order, tiers, rule, countries, names, fonts);
                            const auto b =
                                look(*turned, cities, order, tiers, rule, countries, names, fonts);
                            ++s.views;
                            s.dots += static_cast<double>(a.dots.size());
                            s.countries += static_cast<double>(a.countries.size());
                            s.names += static_cast<double>(a.names.size());
                            for (std::size_t i = 0; i < a.boxes.size(); ++i)
                                s.covered += std::any_of(
                                    a.marks.begin(), a.marks.end(), [&](const auto& mark) {
                                        const auto &m = mark.second, &n = a.boxes[i];
                                        return mark.first != a.owner[i] && m.left < n.right &&
                                               n.left < m.right && m.top < n.bottom &&
                                               n.top < m.bottom;
                                    });
                            for (std::size_t i = 0; i < a.marks.size(); ++i)
                                for (std::size_t j = 0; j < i; ++j) {
                                    const int dx = a.marks[i].second.left - a.marks[j].second.left;
                                    const int dy = a.marks[i].second.top - a.marks[j].second.top;
                                    s.clusters += dx * dx + dy * dy < 18 * 18;
                                }
                            std::set<std::string> with_dot;
                            int x, y;
                            for (std::uint32_t id = 0; id < cities.size(); ++id) {
                                const bool shown = a.dots.count(id) != 0;
                                if (shown)
                                    with_dot.insert(cities[id].country);
                                if (!in_view(*camera, cities[id].at, x, y))
                                    continue;
                                s.anchors += cities[id].anchor;
                                s.anchors_shown += cities[id].anchor && shown;
                                s.anchors_named += cities[id].anchor && a.names.count(id) != 0;
                                s.capitals += cities[id].capital;
                                s.capitals_shown += cities[id].capital && shown;
                            }
                            s.places += static_cast<double>(with_dot.size());
                            const auto city = [&](std::uint32_t id) {
                                return in_view(*camera, cities[id].at, x, y) &&
                                       in_view(*turned, cities[id].at, x, y);
                            };
                            const auto country = [&](std::size_t id) {
                                return in_view(*camera, countries[id].anchor, x, y) &&
                                       in_view(*turned, countries[id].anchor, x, y);
                            };
                            churn(a.dots, b.dots, city, s.dot_changed, s.dot_all);
                            churn(a.names, b.names, city, s.name_changed, s.name_all);
                            churn(a.countries, b.countries, country, s.land_changed, s.land_all);
                            std::vector<Dot> dots;
                            dots.reserve(cities.size());
                            const auto start = std::chrono::steady_clock::now();
                            for (int i = 0; i < 20; ++i)
                                admit(*camera, cities, order, rule, dots);
                            s.ns += std::chrono::duration<double, std::nano>(
                                        std::chrono::steady_clock::now() - start)
                                        .count() /
                                    20;
                        }
                        const auto share = [](double part, double whole) {
                            return whole > 0 ? part / whole : 0.0;
                        };
                        std::printf(
                            "%s\t%s\t%s\t%dx%d\t%.2f\t%.0f\t%.2f\t%.2f\t%.2f\t%.2f\t%.2f\t%.2f"
                            "\t%.3f\t%.3f\t%.3f\t%.4f\t%.4f\t%.4f\t%.0f\n",
                            ranking.c_str(), rule.name, group.c_str(), size[0], size[1], zoom,
                            s.views, s.dots / s.views, s.countries / s.views, s.names / s.views,
                            s.covered / s.views, s.clusters / s.views, s.places / s.views,
                            share(s.anchors_shown, s.anchors), share(s.anchors_named, s.anchors),
                            share(s.capitals_shown, s.capitals), share(s.dot_changed, s.dot_all),
                            share(s.name_changed, s.name_all), share(s.land_changed, s.land_all),
                            s.ns / s.views);
                    }
    }
}
