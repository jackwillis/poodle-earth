// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
#pragma once
#include "globe/find.hpp"
#include <X11/Xlib.h>
#include <optional>
#include <vector>
namespace globe {
// The Find window (#393, first slice): a separate top-level utility window with the filter row,
// the query field and the result list, drawn from the portable FindList. It reports a chosen
// result; the application turns that into FindChosen. Placement is provisional (#148 decides
// the workspace): it opens beside the toolbar.
class FindPlacesWindow {
  public:
    static constexpr int kWidth = 260, kHeight = 300;
    struct Result {
        bool handled = false;
        std::optional<Selection> chosen; // Return, or a double-click on a row
    };
    FindPlacesWindow(Display* display, const Countries* countries, const Places* places);
    ~FindPlacesWindow();
    FindPlacesWindow(const FindPlacesWindow&) = delete;
    FindPlacesWindow& operator=(const FindPlacesWindow&) = delete;
    // Creates the window (unmapped) as a utility window for `owner`.
    void attach(Window owner, Atom wm_delete, int x, int y);
    // Shows it, raised and focused, keeping the last query; hides it.
    void open();
    void close();
    bool is_open() const { return open_; }
    Window window() const { return window_; }
    // The chrome font, from the role table; null keeps the server default. It belongs to the
    // caller.
    void set_font(XFontStruct* font);
    Result handle(const XEvent& event);
    const FindList& list() const { return list_; }
    // Rows the list area shows at the current font.
    std::size_t visible_rows() const;

  private:
    void draw();
    void take_focus();
    bool typed_for_find(const XEvent& event) const;
    int row_height() const;
    int list_top() const;
    Display* display_;
    const Countries* countries_;
    const Places* places_;
    std::vector<Selection> storage_;
    FindList list_;
    Window window_ = 0;
    Atom wm_delete_ = 0;
    GC gc_ = nullptr;
    XFontStruct* font_ = nullptr;
    bool open_ = false, wants_focus_ = false;
    // Set by open(), cleared by a click elsewhere: keys sent before Find had the focus are its own.
    bool claims_keys_ = false;
    unsigned long focus_request_ = 0; // serial of the last request for the focus
    Time last_click_ = 0;
    std::size_t last_row_ = static_cast<std::size_t>(-1);
};
} // namespace globe
