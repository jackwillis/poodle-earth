// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace globe {

// What a piece of text is for. Call sites ask for a role; the table says family class, face and
// size, and each frontend resolves the role once to a native font. See docs/design/typography.md
// (font roles v1).
enum class FontRole : std::uint8_t {
    chrome,
    card_heading,
    card_body,
    country_name,
    city_large,
    city_small,
    tooltip,
    scale_numerals,
};
constexpr std::size_t kFontRoleCount = 8;

// Sans is Helvetica, serif is Palatino, mono is Monaco or Courier.
enum class FontClass : std::uint8_t { sans, serif, mono };
enum class Numerals : std::uint8_t { proportional, tabular };

struct RoleSpec {
    FontClass family;
    bool bold;
    std::uint8_t classic_points; // 0: the role is not drawn on Classic
    std::uint8_t x11_pixels;     // 0: the role is not drawn with an X11 font
    Numerals numerals;
    // The Classic role uses the system font (font number 0), so 0 from a font lookup is not
    // "missing".
    bool classic_system_font;
};

const RoleSpec& role_spec(FontRole role);

// Family names to try, best first. X11 names are lower-case XLFD family fields; Classic names are
// QuickDraw font names. The last X11 entry is a last resort that always exists on a core-font
// server.
std::span<const std::string_view> x11_families(FontClass family);
std::span<const std::string_view> classic_families(FontClass family);

// A scalable core font is never drawn below this size: unhinted outlines lose stems at 9 px.
constexpr std::uint8_t kX11MinScalablePixels = 10;

// Whether a family exists in the given face and size. The adapter decides how to look.
using FamilyProbe = bool (*)(void* context, std::string_view family, bool bold, int size);

// Index of the first family the probe accepts, or nothing. Probes are called in order and stop at
// the first success.
std::optional<std::size_t> first_available(std::span<const std::string_view> families,
                                           FamilyProbe probe, void* context, bool bold, int size);

// The Classic family to draw a role in: the first name in the role's Classic list that the probe
// accepts, asked with the role's face and point size. Nothing when the role uses the system font
// (no probe is made) or when no listed family is installed; the adapter then keeps the system
// font.
std::optional<std::string_view> classic_role_family(FontRole role, FamilyProbe probe,
                                                    void* context);

} // namespace globe
