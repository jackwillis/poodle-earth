// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
#pragma once

#include "globe/font_roles.hpp"
#include <X11/Xlib.h>
#include <array>
#include <cstddef>
#include <string_view>

namespace globe {

// The X11 core fonts for the sans roles, resolved once from the role table (globe/font_roles.hpp).
// One family serves every role: the first family the server offers in the plain face. A bold or
// smaller face exists only if that same family has it, and `fixed`, the last resort, has neither. A
// role with no face gets a null font and the caller falls back to its plain face. Owns the fonts it
// loaded.
class RoleFonts {
  public:
    explicit RoleFonts(Display* display);
    ~RoleFonts();
    RoleFonts(const RoleFonts&) = delete;
    RoleFonts& operator=(const RoleFonts&) = delete;

    // Null for a role drawn without an X11 core font (the scale numerals), for another family
    // class, and for a face the chosen family lacks.
    XFontStruct* font(FontRole role) const;
    // The chosen family, or empty if the server offers none (not even `fixed`).
    std::string_view family() const { return family_; }

  private:
    struct Face {
        bool bold = false;
        int pixels = 0;
        XFontStruct* font = nullptr;
    };
    Display* display_;
    std::string_view family_;
    std::array<Face, kFontRoleCount> faces_{};
    std::size_t count_ = 0;
};

} // namespace globe
