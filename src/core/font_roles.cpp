// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
#include "globe/font_roles.hpp"

namespace globe {
namespace {

// Sizes are the ones the code used before the table, so adopting it changes no pixels.
constexpr std::array<RoleSpec, kFontRoleCount> kRoles{{
    // family, bold, classic pt, x11 px, numerals, classic system font
    {FontClass::sans, false, 12, 12, Numerals::proportional, true},  // chrome
    {FontClass::sans, true, 12, 12, Numerals::proportional, false},  // card_heading
    {FontClass::sans, false, 12, 12, Numerals::tabular, false},      // card_body
    {FontClass::sans, true, 10, 12, Numerals::proportional, false},  // country_name
    {FontClass::sans, false, 10, 12, Numerals::proportional, false}, // city_large
    {FontClass::sans, false, 9, 10, Numerals::proportional, false},  // city_small
    {FontClass::sans, false, 10, 12, Numerals::proportional, false}, // tooltip
    {FontClass::mono, false, 9, 0, Numerals::tabular, false},        // scale_numerals
}};

// Only names seen on a real X server are listed (docs/design/font-inventory-2026-11-28.md).
constexpr std::array<std::string_view, 5> kX11Sans{"helvetica", "liberation sans", "luxi sans",
                                                   "bitstream vera sans", "fixed"};
constexpr std::array<std::string_view, 4> kX11Serif{"palatino", "liberation serif", "utopia",
                                                    "fixed"};
constexpr std::array<std::string_view, 4> kX11Mono{"liberation mono", "luxi mono",
                                                   "courier 10 pitch", "fixed"};
constexpr std::array<std::string_view, 2> kClassicSans{"Helvetica", "Geneva"};
constexpr std::array<std::string_view, 3> kClassicSerif{"Palatino", "New York", "Times"};
constexpr std::array<std::string_view, 2> kClassicMono{"Monaco", "Courier"};

} // namespace

const RoleSpec& role_spec(FontRole role) {
    return kRoles[static_cast<std::size_t>(role)];
}

std::span<const std::string_view> x11_families(FontClass family) {
    switch (family) {
    case FontClass::sans:
        return kX11Sans;
    case FontClass::serif:
        return kX11Serif;
    case FontClass::mono:
        return kX11Mono;
    }
    return kX11Sans;
}

std::span<const std::string_view> classic_families(FontClass family) {
    switch (family) {
    case FontClass::sans:
        return kClassicSans;
    case FontClass::serif:
        return kClassicSerif;
    case FontClass::mono:
        return kClassicMono;
    }
    return kClassicSans;
}

std::optional<std::size_t> first_available(std::span<const std::string_view> families,
                                           FamilyProbe probe, void* context, bool bold, int size) {
    if (probe == nullptr)
        return std::nullopt;
    for (std::size_t i = 0; i < families.size(); ++i)
        if (probe(context, families[i], bold, size))
            return i;
    return std::nullopt;
}

std::optional<std::string_view> classic_role_family(FontRole role, FamilyProbe probe,
                                                    void* context) {
    const RoleSpec& spec = role_spec(role);
    if (spec.classic_system_font || spec.classic_points == 0)
        return std::nullopt;
    const auto families = classic_families(spec.family);
    const auto found = first_available(families, probe, context, spec.bold, spec.classic_points);
    if (!found)
        return std::nullopt;
    return families[*found];
}

} // namespace globe
