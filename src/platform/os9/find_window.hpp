// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
#pragma once
#include "globe/find.hpp"
#include <Windows.h>
#include <optional>
#include <vector>
namespace globe {
// The Find window (#393, first slice), from Edit > Find... (Command-F): the filter row, the query
// field and the result list, drawn from the portable FindList with QuickDraw. It reports a chosen
// result; the application turns that into FindChosen. Placement is provisional (#148).
class FindPlacesWindow {
  public:
    static constexpr short kWidth = 260, kHeight = 300;
    FindPlacesWindow(const Countries* countries, const Places* places);
    FindPlacesWindow(const FindPlacesWindow&) = delete;
    FindPlacesWindow& operator=(const FindPlacesWindow&) = delete;
    ~FindPlacesWindow();
    // Shows it in front, keeping the last query.
    bool open();
    void close();
    WindowPtr window() const { return window_; }
    void draw();
    // A keyDown while this window is in front (the event's message). Escape closes it.
    std::optional<Selection> key(unsigned long message);
    // A press at window-local `local` at tick count `when`; a double-click on a row chooses it.
    std::optional<Selection> mouse_down(Point local, unsigned long when);

  private:
    short row_height() const;
    short visible_rows() const;
    std::vector<Selection> storage_;
    FindList list_;
    const Countries* countries_;
    const Places* places_;
    WindowPtr window_ = nullptr;
    unsigned long last_click_ = 0;
    std::size_t last_row_ = static_cast<std::size_t>(-1);
};
} // namespace globe
