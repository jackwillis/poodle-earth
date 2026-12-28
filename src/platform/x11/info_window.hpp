// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
#pragma once
#include "globe/countries.hpp"
#include "globe/wrap.hpp"
#include <X11/Xlib.h>
namespace globe {
class InfoWindow {
  public:
    explicit InfoWindow(Display* display) : display_(display) {}
    ~InfoWindow();
    // A child of `owner` (the one Globe window), at (x, y), `width` x `height`.
    void attach(Window owner, int x, int y, int width, int height);
    // Moves and resizes it with the main window; rewraps the text.
    void place(int x, int y, int width, int height);
    void set_visible(bool on); // with the sidebar (#404)
    void show(InfoCard card);
    const InfoCard& card() const { return card_; }
    bool handle(const XEvent& event);
    std::size_t scrolls() const { return scrolls_; }
    // The card heading and body fonts, from the role table. Either may be null (the GC's font is
    // used). The body font is also what the text is wrapped in. The fonts belong to the caller.
    void set_fonts(XFontStruct* heading, XFontStruct* body);
    XFontStruct* heading_font() const { return heading_; }
    XFontStruct* body_font() const { return body_; }
    // The font id the GC will draw the next text in, for tests: the body font, or the server
    // default when there is none. Never the heading font.
    Font gc_font() const;
    // The title as drawn: wrapped in the heading font to at most kTitleRows rows (#367). The last
    // row keeps any remaining text and is clipped at the card's edge.
    static constexpr unsigned kTitleRows = 2;
    unsigned title_rows() const { return title_.count; }
    std::string_view title_row(unsigned i) const { return title_.rows[i]; }
    // Where the first body line's baseline sits, below the title rows.
    int body_top() const;

  private:
    void draw();
    void rewrap();
    void apply_fonts();
    void scroll(int lines);
    int visible_lines() const;
    Display* display_;
    Window window_ = 0;
    GC gc_ = nullptr;
    GC heading_gc_ = nullptr; // draws the title; the body GC never takes the heading font
    XFontStruct* heading_ = nullptr;
    XFontStruct* body_ = nullptr;
    bool body_applied_ = false; // the body GC has been given a body font
    InfoCard card_{};
    WrappedCard wrapped_{};
    WrappedCard title_{};
    int title_step_ = 0; // baseline-to-baseline distance of title rows, from the heading font
    int width_ = 220, height_ = 150, offset_ = 0;
    std::size_t scrolls_ = 0;
};
} // namespace globe
