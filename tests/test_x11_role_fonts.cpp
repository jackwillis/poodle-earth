// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// RoleFonts resolves the sans roles on a real X server, and the info card, looks palette and
// preferences pane hold the fonts they were given. What the server offers decides the expected
// answers, so the test holds with or without a Helvetica core font.
#include "check.hpp"
#include "info_window.hpp"
#include "prefs_pane.hpp"
#include "role_fonts.hpp"
#include "style_window.hpp"
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <cctype>
#include <cstdio>
#include <string>
using namespace globe;

// The XLFD name a loaded font was opened from, lower-cased: servers differ in capitalisation
// (NetBSD's bitmap fonts are "-Adobe-Helvetica-Bold-R-Normal-…").
static std::string font_name(Display* d, XFontStruct* font) {
    Atom value = 0;
    if (!font || !XGetFontProperty(font, XA_FONT, &value))
        return "";
    char* raw = XGetAtomName(d, value);
    std::string name = raw ? raw : "";
    if (raw)
        XFree(raw);
    for (char& c : name)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return name;
}

int main() {
    Display* d = XOpenDisplay(nullptr);
    if (!d)
        return 3;
    {
        RoleFonts fonts(d);
        CHECK(!fonts.family().empty()); // a core-font server always has `fixed`
        XFontStruct* body = fonts.font(FontRole::card_body);
        CHECK(body != nullptr);
        // One face per (bold, size): roles that share a spec share the font.
        CHECK(fonts.font(FontRole::chrome) == body);
        CHECK(fonts.font(FontRole::city_large) == body);
        CHECK(fonts.font(FontRole::tooltip) == body);
        CHECK(fonts.font(FontRole::card_heading) == fonts.font(FontRole::country_name));
        // Roles with no X11 core font get none.
        CHECK(fonts.font(FontRole::scale_numerals) == nullptr);
        const std::string family(fonts.family());
        std::printf("family %s; body %s; heading %s; small %s\n", family.c_str(),
                    font_name(d, body).c_str(),
                    font_name(d, fonts.font(FontRole::card_heading)).c_str(),
                    font_name(d, fonts.font(FontRole::city_small)).c_str());
        if (family == "fixed") {
            // The last resort has no bold and no 10-pixel face: those roles fall back to the plain
            // one.
            CHECK(fonts.font(FontRole::card_heading) == nullptr);
            CHECK(fonts.font(FontRole::city_small) == nullptr);
        } else {
            // Wherever a bold or small face exists it is the same family, and it is the right face.
            if (XFontStruct* bold = fonts.font(FontRole::card_heading)) {
                CHECK(font_name(d, bold).find("-bold-") != std::string::npos);
                CHECK(font_name(d, bold).find(family) != std::string::npos);
            }
            CHECK(font_name(d, body).find("-medium-") != std::string::npos);
            CHECK(font_name(d, body).find(family) != std::string::npos);
            if (XFontStruct* small = fonts.font(FontRole::city_small))
                CHECK(font_name(d, small).find(family) != std::string::npos);
        }

        // The windows keep the fonts they are given, before and after they exist.
        const Window owner = XCreateSimpleWindow(d, DefaultRootWindow(d), 0, 0, 400, 300, 0, 0, 0);
        InfoWindow info(d);
        info.set_fonts(fonts.font(FontRole::card_heading), body);
        info.attach(owner, 0, 0, 220, 150);
        CHECK(info.heading_font() == fonts.font(FontRole::card_heading));
        CHECK(info.body_font() == body);
        InfoCard card;
        card.title = "A title";
        card.lines[0] =
            "A line of body text that is long enough to need wrapping in a narrow card.";
        card.line_count = 1;
        info.show(card); // wraps in the body font and draws; must not crash with either font null
        // The GC drawing the body is never left on the heading font. With a body font it is the
        // body font; with none it is the server default, even when a heading font is set.
        InfoWindow reference(d);
        reference.attach(owner, 0, 0, 220, 150);
        const Font server_default = reference.gc_font();
        CHECK(server_default != 0);
        CHECK(info.gc_font() == body->fid);
        info.set_fonts(fonts.font(FontRole::card_heading), nullptr);
        info.show(card);
        CHECK(info.gc_font() == server_default);
        info.set_fonts(nullptr, nullptr);
        info.show(card);
        CHECK(info.gc_font() == server_default);
        info.set_fonts(fonts.font(FontRole::card_heading), body);
        info.show(card);
        CHECK(info.gc_font() == body->fid);
        StyleWindow looks(d);
        looks.set_font(body);
        looks.attach(owner, 0, 160, 0);
        CHECK(looks.font() == body);
        PrefsPane prefs(d);
        prefs.attach(owner, 0, 240, Preferences{});
        prefs.set_font(body);
        CHECK(prefs.font() == body);
        XSync(d, False);
        XDestroyWindow(d, owner);
    }
    XCloseDisplay(d);
    std::printf("x11 role fonts: %d failures\n", test::failures());
    return test::failures() ? 1 : 0;
}
