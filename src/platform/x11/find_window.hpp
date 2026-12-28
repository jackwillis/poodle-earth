// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
#pragma once
#include "globe/find.hpp"
#include <X11/Xlib.h>
#include <optional>
#include <vector>
namespace globe {
// The Find window (#393, first slice): a separate top-level utility window with the filter row,
// the query field and the result list. The search itself is Model::find: this window turns events
// into messages, and shows the results derived from it (FindList). Placement is provisional (#148
// decides the workspace): it opens beside the toolbar.
class FindPlacesWindow {
  public:
    static constexpr int kWidth = 260, kHeight = 300;
    struct Result {
        bool handled = false;
        std::optional<Msg> msg; // what the reader asked for; send it through update()
    };
    FindPlacesWindow(Display* display, const Countries* countries, const Places* places);
    ~FindPlacesWindow();
    FindPlacesWindow(const FindPlacesWindow&) = delete;
    FindPlacesWindow& operator=(const FindPlacesWindow&) = delete;
    // Creates the window (unmapped) as a utility window for `owner`.
    void attach(Window owner, Atom wm_delete, int x, int y);
    // Effects::find: shows, hides or redraws the window for `session`. `forward`: the reader asked
    // for Find, so it is raised and takes the focus even if it is open.
    void follow(const FindSession& session, bool forward);
    bool is_open() const { return open_; }
    Window window() const { return window_; }
    // The chrome font, from the role table; null keeps the server default. It belongs to the
    // caller.
    void set_font(XFontStruct* font);
    // `now` is the time a choice is stamped with.
    Result handle(const XEvent& event, std::uint64_t now);
    const FindList& list() const { return list_; }
    // Rows the list area shows at the current font.
    std::size_t visible_rows() const;

  private:
    void open();
    void close();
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
