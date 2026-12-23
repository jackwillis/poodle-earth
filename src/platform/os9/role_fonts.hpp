// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// Resolves a shared font role (include/globe/font_roles.hpp) to an installed QuickDraw font: the
// first family in the role's Classic list that `GetFNum` finds, at the role's point size and face.
// When none is installed, or the role is a system-font role, the system font (number 0) is used.
#pragma once
#include "globe/font_roles.hpp"
#include <Quickdraw.h>
namespace globe {
struct ClassicFont {
    short family; // 0: the system font
    short size;
    Style face;
};
// Looks the family up on every call, so a font installed or removed while running is honoured.
ClassicFont classic_font(FontRole role);
// Makes `font` the current port's text font, size and face.
void use_font(const ClassicFont& font);
} // namespace globe
