// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
#include "check.hpp"
#include "globe/font_roles.hpp"
#include <set>
#include <string>
#include <utility>
#include <vector>
using namespace globe;

namespace {
// A server that has exactly these (family, bold) pairs, at any size; it records every probe in
// order.
struct FakeServer {
    std::set<std::pair<std::string, bool>> has;
    std::vector<std::string> asked;
    std::vector<int> sizes;
};
bool probe(void* context, std::string_view family, bool bold, int size) {
    auto& server = *static_cast<FakeServer*>(context);
    server.asked.emplace_back(family);
    server.sizes.push_back(size);
    return server.has.count({std::string(family), bold}) != 0;
}
} // namespace

int main() {
    // The table: eight roles, in the order the enum promises.
    const RoleSpec& country = role_spec(FontRole::country_name);
    CHECK(country.family == FontClass::sans && country.bold && country.classic_points == 10 &&
          country.x11_pixels == 12);
    const RoleSpec& large = role_spec(FontRole::city_large);
    const RoleSpec& small = role_spec(FontRole::city_small);
    CHECK(!large.bold && large.classic_points == 10 && large.x11_pixels == 12);
    CHECK(!small.bold && small.classic_points == 9 && small.x11_pixels == 10);
    const RoleSpec& heading = role_spec(FontRole::card_heading);
    CHECK(heading.family == FontClass::sans && heading.bold && heading.classic_points == 12);
    CHECK(role_spec(FontRole::card_body).numerals == Numerals::tabular);
    CHECK(role_spec(FontRole::chrome).classic_system_font);
    for (const auto role :
         {FontRole::card_heading, FontRole::card_body, FontRole::country_name, FontRole::city_large,
          FontRole::city_small, FontRole::tooltip, FontRole::scale_numerals})
        CHECK(!role_spec(role).classic_system_font);
    const RoleSpec& scale = role_spec(FontRole::scale_numerals);
    CHECK(scale.family == FontClass::mono && scale.numerals == Numerals::tabular &&
          scale.x11_pixels == 0 && scale.classic_points == 9);
    // The tooltip is drawn like a large city's name.
    const RoleSpec& tip = role_spec(FontRole::tooltip);
    CHECK(tip.family == large.family && tip.bold == large.bold &&
          tip.x11_pixels == large.x11_pixels);
    // No scalable X11 font below the floor, whatever the role.
    for (std::size_t i = 0; i < kFontRoleCount; ++i) {
        const auto& spec = role_spec(static_cast<FontRole>(i));
        CHECK(spec.x11_pixels == 0 || spec.x11_pixels >= kX11MinScalablePixels);
    }

    // Fallback lists: the ones the design note fixes, no empty or repeated names, last resort last.
    for (const auto family : {FontClass::sans, FontClass::serif, FontClass::mono}) {
        for (const auto list : {x11_families(family), classic_families(family)}) {
            CHECK(!list.empty());
            std::set<std::string_view> seen;
            for (const auto name : list) {
                CHECK(!name.empty());
                CHECK(seen.insert(name).second);
            }
        }
        CHECK(x11_families(family).back() == "fixed");
    }
    CHECK(x11_families(FontClass::sans).front() == "helvetica");
    CHECK(x11_families(FontClass::sans)[1] == "liberation sans");
    CHECK(classic_families(FontClass::sans).front() == "Helvetica");
    CHECK(classic_families(FontClass::sans)[1] == "Geneva");
    CHECK(classic_families(FontClass::serif).front() == "Palatino");
    CHECK(classic_families(FontClass::mono).front() == "Monaco");

    // Resolution: the first family the probe accepts, tried in order, stopping there.
    const auto families = x11_families(FontClass::sans);
    FakeServer both{{{"helvetica", false}, {"liberation sans", false}, {"fixed", false}}, {}, {}};
    CHECK(first_available(families, probe, &both, false, 12) == 0);
    CHECK(both.asked.size() == 1 && both.sizes[0] == 12);
    FakeServer later{{{"liberation sans", false}, {"fixed", false}}, {}, {}};
    CHECK(first_available(families, probe, &later, false, 12) == 1);
    CHECK(later.asked.size() == 2 && later.asked[0] == "helvetica" &&
          later.asked[1] == "liberation sans");
    FakeServer last{{{"fixed", false}}, {}, {}};
    CHECK(first_available(families, probe, &last, false, 12) == families.size() - 1);
    FakeServer none;
    CHECK(!first_available(families, probe, &none, false, 12));
    CHECK(none.asked.size() == families.size());
    // The face is part of the question: a server with only plain faces has no bold one.
    FakeServer plain_only{{{"helvetica", false}, {"fixed", false}}, {}, {}};
    CHECK(first_available(families.first(1), probe, &plain_only, true, 12) == std::nullopt);
    CHECK(first_available(families.first(1), probe, &plain_only, false, 12) == 0);
    // No probe, no family.
    CHECK(!first_available(families, nullptr, nullptr, false, 12));
    CHECK(!first_available({}, probe, &both, false, 12));

    // Classic roles: the card heading asks for bold Helvetica at 12 points, then Geneva.
    FakeServer mac{{{"Helvetica", true}, {"Geneva", true}}, {}, {}};
    CHECK(classic_role_family(FontRole::card_heading, probe, &mac) ==
          std::string_view("Helvetica"));
    CHECK(mac.asked.size() == 1 && mac.sizes[0] == 12);
    FakeServer geneva_only{{{"Geneva", true}}, {}, {}};
    CHECK(classic_role_family(FontRole::card_heading, probe, &geneva_only) ==
          std::string_view("Geneva"));
    CHECK(geneva_only.asked.size() == 2 && geneva_only.asked[0] == "Helvetica");
    // Nothing installed: the adapter keeps the system font.
    FakeServer bare;
    CHECK(!classic_role_family(FontRole::card_heading, probe, &bare));
    CHECK(bare.asked.size() == classic_families(FontClass::sans).size());
    // A system-font role never probes: font number 0 is the system font, not a missing family.
    FakeServer untouched{{{"Helvetica", false}}, {}, {}};
    CHECK(!classic_role_family(FontRole::chrome, probe, &untouched));
    CHECK(untouched.asked.empty());
    // The face and size come from the role: a city name asks for plain Helvetica at 9 points.
    FakeServer sized{{{"Helvetica", false}}, {}, {}};
    CHECK(classic_role_family(FontRole::city_small, probe, &sized) ==
          std::string_view("Helvetica"));
    CHECK(sized.sizes.size() == 1 && sized.sizes[0] == 9);
    CHECK(!classic_role_family(FontRole::card_heading, probe, &sized)); // no bold face listed
    return TEST_MAIN_RESULT();
}
