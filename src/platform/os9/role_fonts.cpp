// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
#include "role_fonts.hpp"
#include <Fonts.h>
#include <algorithm>
namespace globe {
namespace {
// GetFNum gives 0 for a missing name, which is also the system font's number. No name in the
// Classic lists is the system font, so 0 here means "not installed".
short font_number(std::string_view name) {
    Str255 text;
    const auto n = static_cast<unsigned char>(std::min<std::size_t>(name.size(), 255));
    text[0] = n;
    for (unsigned char i = 0; i < n; ++i)
        text[i + 1] = static_cast<unsigned char>(name[i]);
    short number = 0;
    GetFNum(text, &number);
    return number;
}
// QuickDraw draws any size and synthesizes a missing bold face, so only the family is checked.
bool installed(void*, std::string_view family, bool, int) {
    return font_number(family) != 0;
}
} // namespace
ClassicFont classic_font(FontRole role) {
    const RoleSpec& spec = role_spec(role);
    const auto family = classic_role_family(role, installed, nullptr);
    return ClassicFont{family ? font_number(*family) : short{0},
                       static_cast<short>(spec.classic_points ? spec.classic_points : 12),
                       static_cast<Style>(spec.bold ? bold : normal)};
}
void use_font(const ClassicFont& font) {
    TextFont(font.family);
    TextSize(font.size);
    TextFace(font.face);
}
} // namespace globe
