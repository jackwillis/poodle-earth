// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// Label text with an edge, drawn on a real X server. The expected picture is worked out here from
// the plain letters alone, so it does not depend on how the program draws the edge.
#include "check.hpp"
#include "globe/font_roles.hpp"
#include "xlfd.hpp"
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <string>
#include <vector>
static bool g_refuse = false;
static int g_refusals = 0;
// A refusal comes from the server, as it would for lack of memory: this depth does not exist.
static Pixmap make_pixmap_maybe(Display* d, Drawable on, unsigned w, unsigned h, unsigned depth) {
    if (g_refuse)
        ++g_refusals;
    return XCreatePixmap(d, on, w, h, g_refuse ? 77 : depth);
}
#define XCreatePixmap make_pixmap_maybe
#include "label_ink.hpp"
#undef XCreatePixmap
using namespace globe;

namespace {
constexpr int kW = 160, kH = 40, kX = 20, kY = 24;
constexpr unsigned long kMap = 0x5096CD, kDark = 0x000000, kLight = 0xFFFFFF;

struct Page {
    Display* d;
    Pixmap pixmap;
    GC gc;
    Page(Display* display, XFontStruct* font) : d(display) {
        pixmap = XCreatePixmap(d, DefaultRootWindow(d), kW, kH,
                               static_cast<unsigned>(DefaultDepth(d, DefaultScreen(d))));
        gc = XCreateGC(d, pixmap, 0, nullptr);
        XSetFont(d, gc, font->fid);
        wipe();
    }
    ~Page() {
        XFreeGC(d, gc);
        XFreePixmap(d, pixmap);
    }
    void wipe() {
        XSetForeground(d, gc, kMap);
        XFillRectangle(d, pixmap, gc, 0, 0, kW, kH);
    }
    std::vector<unsigned long> pixels() const {
        std::vector<unsigned long> out;
        XImage* image = XGetImage(d, pixmap, 0, 0, kW, kH, AllPlanes, ZPixmap);
        for (int y = 0; y < kH; ++y)
            for (int x = 0; x < kW; ++x)
                out.push_back(XGetPixel(image, x, y) & 0xFFFFFFUL);
        XDestroyImage(image);
        return out;
    }
};

std::vector<unsigned long> expected(Page& page, std::string_view text, int at_x, LabelStyle style,
                                    bool swapped) {
    page.wipe();
    XSetForeground(page.d, page.gc, kDark);
    XDrawString(page.d, page.pixmap, page.gc, at_x, kY, text.data(), static_cast<int>(text.size()));
    const auto letters = page.pixels();
    page.wipe();
    const bool light_text = (style == LabelStyle::light) != swapped;
    std::vector<unsigned long> out(letters.size(), kMap);
    const auto lettered = [&](int x, int y) {
        return x >= 0 && y >= 0 && x < kW && y < kH &&
               letters[static_cast<std::size_t>(y * kW + x)] == kDark;
    };
    for (int y = 0; y < kH; ++y)
        for (int x = 0; x < kW; ++x) {
            bool edge = false;
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx) {
                    const bool counts = style == LabelStyle::shadow  ? dx == -1 && dy == -1
                                        : style == LabelStyle::halo4 ? dx == 0 || dy == 0
                                                                     : true;
                    edge |= counts && lettered(x + dx, y + dy);
                }
            auto& pixel = out[static_cast<std::size_t>(y * kW + x)];
            if (lettered(x, y))
                pixel = light_text ? kLight : kDark;
            else if (edge)
                pixel = light_text ? kDark : kLight;
        }
    return out;
}
} // namespace

int main() {
    Display* d = XOpenDisplay(nullptr);
    if (!d)
        return 3;
    XFontStruct* font = nullptr;
    for (const auto family : x11_families(role_spec(FontRole::city_large).family))
        if (!font)
            font = XLoadQueryFont(d, xlfd_pattern(family, false, 12).c_str());
    if (!font)
        return 77;
    Page page(d, font);

    static const std::string kNames[] = {"Mongolia", "Xi'an", "fjord WAVY"};
    for (const auto style :
         {LabelStyle::shadow, LabelStyle::halo4, LabelStyle::halo8, LabelStyle::light})
        for (const bool masks : {false, true}) {
            LabelInk ink(d);
            ink.set_style(style, masks);
            for (int round = 0; round < 2; ++round) // the second round draws from kept masks
                for (const auto& name : kNames)
                    for (const bool swapped : {false, true})
                        for (const int x : {kX, -7}) { // cut by the left side of the picture too
                            // At -7 the hidden letters still throw an edge into view, which this
                            // test's expectation cannot see, so compare from column 1.
                            const auto want = expected(page, name, x, style, swapped);
                            ink.draw(page.pixmap, page.gc, font, name, x, kY, kDark, kLight,
                                     swapped);
                            const auto got = page.pixels();
                            bool same = true;
                            for (std::size_t i = 0; i < got.size(); ++i)
                                same &= got[i] == want[i] || (x < 0 && i % kW == 0);
                            CHECK(same);
                        }
            CHECK(ink.misses() == (masks ? 3U : 0U));
            CHECK(ink.direct() == (masks ? 0U : 24U));
            CHECK(ink.hits() == (masks ? 21U : 0U));
        }

    // More names than the store holds: it stays within both limits and still draws every name.
    std::vector<std::string> many;
    for (int i = 0; i < 400; ++i)
        many.push_back("Name " + std::to_string(i) +
                       (i < 200 ? std::string(60, 'm') : std::string())); // bytes run out first
    LabelInk ink(d);
    ink.set_style(LabelStyle::halo8, true);
    for (const auto& name : many) {
        ink.draw(page.pixmap, page.gc, font, name, kX, kY, kDark, kLight);
        CHECK(ink.bytes() <= LabelInk::kMaxMaskBytes);
    }
    CHECK(ink.misses() == many.size());
    CHECK(ink.misses() - ink.evictions() <= LabelInk::kMaxMasks);
    CHECK(ink.direct() == 0);
    // The latest name is still kept; the first one is made again.
    ink.draw(page.pixmap, page.gc, font, many.back(), kX, kY, kDark, kLight);
    CHECK(ink.hits() == 1);
    ink.draw(page.pixmap, page.gc, font, many.front(), kX, kY, kDark, kLight);
    CHECK(ink.misses() == many.size() + 1);

    // The server refuses a mask: that name and every later one is drawn directly, and is right.
    g_refuse = true;
    for (int i = 0; i < 3; ++i) {
        const auto want = expected(page, kNames[0], kX, LabelStyle::halo8, false);
        ink.draw(page.pixmap, page.gc, font, kNames[0], kX, kY, kDark, kLight);
        CHECK(page.pixels() == want);
    }
    CHECK(g_refusals == 1);
    CHECK(ink.refused());
    CHECK(ink.direct() == 3);
    CHECK(ink.bytes() == 0);

    CHECK(parse_label_style("halo8") == LabelStyle::halo8);
    CHECK(!parse_label_style("glow"));
    XFreeFont(d, font);
    XSync(d, False);
    XCloseDisplay(d);
    return TEST_MAIN_RESULT();
}
