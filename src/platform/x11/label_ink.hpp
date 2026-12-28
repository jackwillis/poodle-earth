// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// How a map label's text is separated from the map under it (experiment, off by default; see
// docs/research/label-halos.md). Text goes on with the server's own font, never with stored glyphs.
#pragma once
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace globe {

enum class LabelStyle : std::uint8_t {
    shadow, // one light copy, one pixel down and right (what the program has always drawn)
    halo4,  // light copies above, below, left and right
    halo8,  // light copies in all eight directions
    light,  // halo8 with the colours swapped: light text, dark halo
};
constexpr std::array<std::string_view, 4> kLabelStyleNames{"shadow", "halo4", "halo8", "light"};
constexpr std::optional<LabelStyle> parse_label_style(std::string_view name) {
    for (std::size_t i = 0; i < kLabelStyleNames.size(); ++i)
        if (kLabelStyleNames[i] == name)
            return static_cast<LabelStyle>(i);
    return std::nullopt;
}
struct InkOffset {
    int x, y;
};
constexpr std::array<InkOffset, 8> kHaloOffsets{
    {{0, -1}, {-1, 0}, {1, 0}, {0, 1}, {-1, -1}, {1, -1}, {-1, 1}, {1, 1}}};
constexpr InkOffset kShadowOffset{1, 1};
constexpr std::span<const InkOffset> edge_offsets(LabelStyle style) {
    if (style == LabelStyle::shadow)
        return {&kShadowOffset, 1};
    return std::span<const InkOffset>(kHaloOffsets).first(style == LabelStyle::halo4 ? 4 : 8);
}
// Pixels the edge adds to the left of and above the letters. To the right and below, every style
// adds one, as the shadow always has.
constexpr int leading_edge(LabelStyle style) {
    return style == LabelStyle::shadow ? 0 : 1;
}

// Draws label text with its edge: either one text request per copy, or from a mask of the finished
// shape that the server keeps. A mask is made once per name, face and style. The masks are bounded
// in number and in bytes, the least recently used goes first, and if the server refuses the memory
// for one, every later label is drawn directly.
class LabelInk {
  public:
    static constexpr std::size_t kMaxMasks = 128;
    static constexpr std::size_t kMaxMaskBytes = std::size_t{64} * 1024;

    explicit LabelInk(Display* display) : display_(display) {}
    ~LabelInk() {
        clear();
        if (bit_gc_)
            XFreeGC(display_, bit_gc_);
        if (fill_gc_)
            XFreeGC(display_, fill_gc_);
    }
    LabelInk(const LabelInk&) = delete;
    LabelInk& operator=(const LabelInk&) = delete;

    void set_style(LabelStyle style, bool masks) {
        clear();
        style_ = style;
        masks_ = masks;
    }
    LabelStyle style() const { return style_; }

    // `text` must stay where it is while a mask of it may be kept: masks are found by its address.
    // `gc` carries the font. `swapped` exchanges the colours of the letters and their edge.
    void draw(Drawable target, GC gc, XFontStruct* font, std::string_view text, int x, int y,
              unsigned long dark, unsigned long light, bool swapped = false) {
        const bool light_text = (style_ == LabelStyle::light) != swapped;
        const unsigned long ink = light_text ? light : dark;
        const unsigned long edge = light_text ? dark : light;
        if (masks_ && draw_mask(target, font, text, x, y, ink, edge))
            return;
        ++direct_;
        XSetForeground(display_, gc, edge);
        for (const auto offset : edge_offsets(style_))
            put_text(target, gc, text, x + offset.x, y + offset.y);
        XSetForeground(display_, gc, ink);
        put_text(target, gc, text, x, y);
    }
    void clear() {
        for (auto& mask : cache_)
            drop(mask);
    }

    std::size_t hits() const { return hits_; }
    std::size_t misses() const { return misses_; }
    std::size_t evictions() const { return evictions_; }
    std::size_t direct() const { return direct_; }
    std::size_t bytes() const { return bytes_; }
    std::size_t peak_bytes() const { return peak_bytes_; }
    bool refused() const { return refused_; }

  private:
    // Two one-bit pictures in one pixmap: the edge copies in the upper half, the letters below.
    struct Mask {
        Pixmap pixmap = 0;
        const char* text = nullptr;
        std::size_t length = 0;
        Font font = 0;
        int left = 0, ascent = 0; // from the text origin to the picture's left column and top row
        int width = 0, height = 0;
        std::size_t bytes = 0;
        std::uint64_t used = 0;
    };

    void put_text(Drawable target, GC gc, std::string_view text, int x, int y) {
        // XDrawString takes the length; the text need not be NUL-terminated.
        // NOLINTNEXTLINE(bugprone-suspicious-stringview-data-usage)
        XDrawString(display_, target, gc, x, y, text.data(), static_cast<int>(text.size()));
    }
    void drop(Mask& mask) {
        if (mask.pixmap)
            XFreePixmap(display_, mask.pixmap);
        bytes_ -= mask.bytes;
        mask = {};
    }
    static int note_error(Display*, XErrorEvent*) {
        error_seen_ = true;
        return 0;
    }
    // The server reports a refused pixmap later, so ask it to answer before drawing on one.
    Pixmap make_pixmap(Drawable target, int width, int height) {
        XSync(display_, False);
        error_seen_ = false;
        const auto previous = XSetErrorHandler(note_error);
        const Pixmap made = XCreatePixmap(display_, target, static_cast<unsigned>(width),
                                          static_cast<unsigned>(height), 1);
        XSync(display_, False);
        XSetErrorHandler(previous);
        return error_seen_ ? 0 : made;
    }
    Mask* find_or_make(Drawable target, XFontStruct* font, std::string_view text) {
        Mask* oldest = nullptr;
        for (auto& mask : cache_) {
            if (mask.pixmap && mask.text == text.data() && mask.length == text.size() &&
                mask.font == font->fid) {
                ++hits_;
                mask.used = ++clock_;
                return &mask;
            }
            if (!oldest || mask.used < oldest->used)
                oldest = &mask;
        }
        ++misses_;
        int direction, ascent, descent;
        XCharStruct bounds{};
        XTextExtents(font, text.data(), static_cast<int>(text.size()), &direction, &ascent,
                     &descent, &bounds);
        Mask made;
        made.left = bounds.lbearing - leading_edge(style_);
        made.ascent = bounds.ascent + leading_edge(style_);
        made.width = bounds.rbearing + 1 - made.left;
        made.height = bounds.descent + 1 + made.ascent;
        if (made.width <= 0 || made.height <= 0)
            return nullptr;
        made.bytes = static_cast<std::size_t>((made.width + 31) / 32) * 4U *
                     static_cast<std::size_t>(2 * made.height);
        if (made.bytes > kMaxMaskBytes)
            return nullptr;
        // The slot is the oldest one or an empty one (never used, so the oldest of all).
        if (oldest->pixmap)
            ++evictions_;
        drop(*oldest);
        while (bytes_ + made.bytes > kMaxMaskBytes) {
            Mask* next = nullptr;
            for (auto& mask : cache_)
                if (mask.pixmap && (!next || mask.used < next->used))
                    next = &mask;
            ++evictions_;
            drop(*next);
        }
        made.pixmap = make_pixmap(target, made.width, 2 * made.height);
        if (!made.pixmap) {
            refused_ = true;
            clear();
            return nullptr;
        }
        if (!bit_gc_)
            bit_gc_ = XCreateGC(display_, made.pixmap, 0, nullptr);
        XSetForeground(display_, bit_gc_, 0);
        XFillRectangle(display_, made.pixmap, bit_gc_, 0, 0, static_cast<unsigned>(made.width),
                       static_cast<unsigned>(2 * made.height));
        XSetForeground(display_, bit_gc_, 1);
        XSetFont(display_, bit_gc_, font->fid);
        for (const auto offset : edge_offsets(style_))
            put_text(made.pixmap, bit_gc_, text, offset.x - made.left, made.ascent + offset.y);
        put_text(made.pixmap, bit_gc_, text, -made.left, made.height + made.ascent);
        made.text = text.data();
        made.length = text.size();
        made.font = font->fid;
        made.used = ++clock_;
        bytes_ += made.bytes;
        peak_bytes_ = peak_bytes_ > bytes_ ? peak_bytes_ : bytes_;
        *oldest = made;
        return oldest;
    }
    bool draw_mask(Drawable target, XFontStruct* font, std::string_view text, int x, int y,
                   unsigned long ink, unsigned long edge) {
        if (refused_)
            return false;
        const Mask* mask = find_or_make(target, font, text);
        if (!mask)
            return false;
        const int left = x + mask->left, top = y - mask->ascent;
        XGCValues values{};
        values.fill_style = FillStippled;
        values.foreground = edge;
        values.stipple = mask->pixmap;
        values.ts_x_origin = left;
        values.ts_y_origin = top;
        constexpr unsigned long kPlace =
            GCForeground | GCStipple | GCTileStipXOrigin | GCTileStipYOrigin;
        if (!fill_gc_)
            fill_gc_ = XCreateGC(display_, target, GCFillStyle, &values);
        XChangeGC(display_, fill_gc_, kPlace, &values);
        const auto width = static_cast<unsigned>(mask->width);
        const auto height = static_cast<unsigned>(mask->height);
        XFillRectangle(display_, target, fill_gc_, left, top, width, height);
        values.foreground = ink;
        values.ts_y_origin = top - mask->height;
        XChangeGC(display_, fill_gc_, GCForeground | GCTileStipYOrigin, &values);
        XFillRectangle(display_, target, fill_gc_, left, top, width, height);
        return true;
    }

    Display* display_;
    LabelStyle style_ = LabelStyle::shadow;
    bool masks_ = false, refused_ = false;
    std::array<Mask, kMaxMasks> cache_{};
    GC bit_gc_ = nullptr, fill_gc_ = nullptr;
    std::uint64_t clock_ = 0;
    std::size_t bytes_ = 0, peak_bytes_ = 0;
    std::size_t hits_ = 0, misses_ = 0, evictions_ = 0, direct_ = 0;
    inline static bool error_seen_ = false; // the program uses X from one thread
};

} // namespace globe
