// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
#include "role_fonts.hpp"
#include "xlfd.hpp"
#include <string>

namespace globe {
namespace {

// Looks for a core font family in one face and size; the font it loads stays in `loaded` on
// success.
struct FontProbe {
    Display* display;
    XFontStruct* loaded;
};
bool probe_font(void* context, std::string_view family, bool bold, int pixels) {
    auto& probe = *static_cast<FontProbe*>(context);
    const std::string name = xlfd_pattern(family, bold, pixels);
    probe.loaded = XLoadQueryFont(probe.display, name.c_str());
    return probe.loaded != nullptr;
}

} // namespace

RoleFonts::RoleFonts(Display* display) : display_(display) {
    // The plain large-city face decides the family, as it did before the table.
    const RoleSpec& primary = role_spec(FontRole::city_large);
    const auto families = x11_families(primary.family);
    FontProbe probe{display_, nullptr};
    const auto first =
        first_available(families, probe_font, &probe, primary.bold, primary.x11_pixels);
    if (!first)
        return;
    family_ = families[*first];
    faces_[count_++] = {primary.bold, primary.x11_pixels, probe.loaded};
    if (family_ == "fixed")
        return;
    const auto one_family = families.subspan(*first, 1);
    for (std::size_t i = 0; i < kFontRoleCount; ++i) {
        const RoleSpec& spec = role_spec(static_cast<FontRole>(i));
        if (spec.family != primary.family || spec.x11_pixels == 0)
            continue;
        bool known = false;
        for (std::size_t k = 0; k < count_; ++k)
            known |= faces_[k].bold == spec.bold && faces_[k].pixels == spec.x11_pixels;
        if (known)
            continue;
        probe.loaded = nullptr;
        first_available(one_family, probe_font, &probe, spec.bold, spec.x11_pixels);
        faces_[count_++] = {spec.bold, spec.x11_pixels, probe.loaded};
    }
}

RoleFonts::~RoleFonts() {
    for (std::size_t i = 0; i < count_; ++i)
        if (faces_[i].font)
            XFreeFont(display_, faces_[i].font);
}

XFontStruct* RoleFonts::font(FontRole role) const {
    const RoleSpec& spec = role_spec(role);
    if (spec.family != role_spec(FontRole::city_large).family || spec.x11_pixels == 0)
        return nullptr;
    for (std::size_t i = 0; i < count_; ++i)
        if (faces_[i].bold == spec.bold && faces_[i].pixels == spec.x11_pixels)
            return faces_[i].font;
    return nullptr;
}

} // namespace globe
