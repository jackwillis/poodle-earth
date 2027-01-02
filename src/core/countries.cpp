// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
#include "globe/countries.hpp"
#include "globe/fixed_text.hpp"
#include <algorithm>
#include <cmath>
namespace globe {
std::optional<CountryScene> CountryScene::create(Countries data) {
    CountryScene out;
    out.data_ = data;
    out.points_.reserve(data.point_count());
    for (std::uint32_t i = 0; i < data.point_count(); ++i)
        out.points_.push_back(to_unit_vector(data.point(i)));
    out.caps_.reserve(data.count());
    for (std::uint32_t i = 0; i < data.count(); ++i) {
        const auto c = data.country(i);
        const auto each = [&](const auto& visit) {
            for (std::uint32_t j = c.first; j < c.first + c.count; ++j)
                for (std::uint32_t k = 0, first = data.ring(j).first; k < data.ring(j).count; ++k)
                    visit(out.points_[first + k]);
        };
        Vec3 sum{};
        each([&](Vec3 p) { sum = sum + p; });
        Cap cap{normalized(sum), 1};
        each([&](Vec3 p) { cap.nearest = std::min(cap.nearest, dot(cap.centre, p)); });
        // Only a cap smaller than a hemisphere holds every edge between its points.
        cap.nearest = cap.nearest > 0.01 ? cap.nearest - 1e-9 : -1;
        out.caps_.push_back(cap);
    }
    return out;
}
int CountryScene::contains(CountryRing ring, Vec3 p) const {
    double winding = 0;
    auto a = points_[ring.first + ring.count - 1];
    for (std::uint32_t i = 0; i < ring.count; ++i) {
        const auto b = points_[ring.first + i], normal = cross(a, b);
        const double n = length(normal);
        if (n > 1e-14 && std::fabs(dot(p, normal)) <= 1e-10 * n &&
            dot(p, a + b) >= 1 + dot(a, b) - 1e-10)
            return -1;
        winding += std::atan2(dot(p, normal), dot(a, b) - dot(p, a) * dot(p, b));
        a = b;
    }
    return winding > kPi ? 1 : 0;
}
bool CountryScene::covers(std::uint32_t id, Vec3 p) const {
    if (caps_[id].nearest > -1 && dot(caps_[id].centre, p) < caps_[id].nearest)
        return false;
    const auto c = data_.country(id);
    for (std::uint32_t j = c.first; j < c.first + c.count; ++j) {
        const auto outer = data_.ring(j);
        if (outer.hole || !contains(outer, p))
            continue;
        bool excluded = false;
        for (std::uint32_t k = c.first; k < c.first + c.count; ++k) {
            const auto hole = data_.ring(k);
            if (hole.hole && hole.parent == j && contains(hole, p)) {
                excluded = true;
                break;
            }
        }
        if (!excluded)
            return true;
    }
    return false;
}
std::optional<std::uint32_t> CountryScene::pick(LatLon point) const {
    if (!std::isfinite(point.lat_deg) || !std::isfinite(point.lon_deg) ||
        std::fabs(point.lat_deg) > 90)
        return std::nullopt;
    const auto p = to_unit_vector(point);
    for (std::uint32_t i = 0; i < data_.count(); ++i)
        if (covers(i, p))
            return i;
    return std::nullopt;
}
InfoCard country_card(const Countries& data, std::uint32_t id, CardLines& storage) {
    InfoCard out;
    out.title = data.name(id);
    if (out.title.empty())
        return out;
    const auto add = [&out](std::string_view line) { out.lines[out.line_count++] = line; };
    add("Country or territory");
    if (const auto facts = data.facts(id); facts && !facts->region.empty()) {
        FixedText region(storage.text[0], sizeof storage.text[0]);
        region.add("Region: ");
        region.add(facts->region);
        add(region.view());
    }
    add("Natural Earth 1:110m / 5.1.1");
    add("Public domain geographic data");
    add("Generalized boundaries; islands omitted.");
    add("Names and disputed areas follow");
    add("Natural Earth's source records.");
    add("naturalearthdata.com");
    return out;
}
} // namespace globe
