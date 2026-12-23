// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
#include "find_window.hpp"
#include "globe/strings.hpp"
#include <Events.h>
#include <Quickdraw.h>
#include <algorithm>
#include <array>
#include <string_view>
namespace globe {
namespace {
constexpr short kTabHeight = 20, kFieldTop = 26, kFieldHeight = 20, kPad = 6;
constexpr std::array<Str, 3> kTabs = {Str::FindAll, Str::FindCountries, Str::FindCities};
constexpr std::array<FindFilter, 3> kFilters = {FindFilter::All, FindFilter::Countries,
                                                FindFilter::Cities};
void pascal_text(unsigned char* out, std::string_view text) {
    const auto n = static_cast<unsigned char>(std::min<std::size_t>(text.size(), 255));
    out[0] = n;
    for (unsigned char i = 0; i < n; ++i)
        out[i + 1] = static_cast<unsigned char>(text[i]);
}
void draw_text(std::string_view text) {
    unsigned char line[256];
    pascal_text(line, text);
    DrawString(line);
}
short text_width(std::string_view text) {
    unsigned char line[256];
    pascal_text(line, text);
    return StringWidth(line);
}
short list_top() {
    return kFieldTop + kFieldHeight + 6;
}
} // namespace

FindPlacesWindow::FindPlacesWindow(const Countries* countries, const Places* places)
    : storage_(find_capacity(countries, places)), list_(countries, places, storage_),
      countries_(countries), places_(places) {}

FindPlacesWindow::~FindPlacesWindow() {
    if (window_)
        DisposeWindow(window_);
}

bool FindPlacesWindow::open() {
    if (!window_) {
        // Provisional placement below the menu bar at the left (#148 decides the workspace).
        Rect bounds{60, 20, static_cast<short>(60 + kHeight), static_cast<short>(20 + kWidth)};
        unsigned char title[256];
        pascal_text(title, tr(Str::FindTitle));
        window_ = NewCWindow(nullptr, &bounds, title, false, noGrowDocProc,
                             reinterpret_cast<WindowPtr>(-1), true, 0);
        if (!window_)
            return false;
    }
    ShowWindow(window_);
    SelectWindow(window_);
    draw();
    return true;
}

void FindPlacesWindow::close() {
    if (window_)
        HideWindow(window_);
}

short FindPlacesWindow::row_height() const {
    return 16;
}
short FindPlacesWindow::visible_rows() const {
    return static_cast<short>((kHeight - list_top() - kPad) / row_height());
}

void FindPlacesWindow::draw() {
    if (!window_)
        return;
    GrafPtr saved;
    GetPort(&saved);
    SetPortWindowPort(window_);
    EraseRect(&window_->portRect);
    TextFont(0);
    TextSize(12);
    TextFace(normal);
    // The filter row: the current one is drawn inverted.
    const short tab_width = kWidth / static_cast<short>(kTabs.size());
    for (std::size_t i = 0; i < kTabs.size(); ++i) {
        const short left = static_cast<short>(i) * tab_width;
        Rect tab{0, left, kTabHeight, static_cast<short>(left + tab_width)};
        FrameRect(&tab);
        MoveTo(static_cast<short>(left + kPad), 15);
        draw_text(tr(kTabs[i]));
        if (kFilters[i] == list_.filter()) {
            InsetRect(&tab, 1, 1);
            InvertRect(&tab);
        }
    }
    // The query field, with a caret; the hint while it is empty.
    Rect field{kFieldTop, static_cast<short>(kPad - 2),
               static_cast<short>(kFieldTop + kFieldHeight), static_cast<short>(kWidth - kPad + 2)};
    FrameRect(&field);
    const auto query = list_.query();
    MoveTo(static_cast<short>(kPad + 2), static_cast<short>(kFieldTop + 15));
    if (query.empty()) {
        draw_text(tr(Str::FindHint));
    } else {
        draw_text(query);
        const short caret = static_cast<short>(kPad + 3 + text_width(query));
        MoveTo(caret, static_cast<short>(kFieldTop + 3));
        LineTo(caret, static_cast<short>(kFieldTop + kFieldHeight - 4));
    }
    // The results, or the no-match message wrapped at spaces.
    std::array<char, 128> row{};
    const auto results = list_.results();
    if (results.empty()) {
        const auto none = find_none_text(query, countries_, places_, row);
        short y = static_cast<short>(list_top() + 12);
        std::size_t start = 0;
        while (start < none.size() && y < kHeight - kPad) {
            std::size_t fit = start;
            for (std::size_t i = start; i <= none.size(); ++i) {
                if (i != none.size() && none[i] != ' ')
                    continue;
                if (text_width(none.substr(start, i - start)) > kWidth - 2 * kPad && fit != start)
                    break;
                fit = i;
            }
            const std::size_t end = fit == start ? none.size() : fit;
            MoveTo(kPad, y);
            draw_text(none.substr(start, end - start));
            start = end + 1;
            y = static_cast<short>(y + row_height());
        }
        SetPort(saved);
        return;
    }
    const auto rows = static_cast<std::size_t>(visible_rows());
    const auto top = list_.top(rows);
    for (std::size_t i = 0; i < rows && top + i < results.size(); ++i) {
        const short y = static_cast<short>(list_top() + static_cast<short>(i) * row_height());
        MoveTo(kPad, static_cast<short>(y + 12));
        draw_text(find_row_text(results[top + i], countries_, places_, row));
        if (top + i == list_.highlighted()) {
            Rect lit{y, 2, static_cast<short>(y + row_height()), static_cast<short>(kWidth - 2)};
            InvertRect(&lit);
        }
    }
    SetPort(saved);
}

std::optional<Selection> FindPlacesWindow::key(unsigned long message) {
    const auto code = (message >> 8) & 0xff;
    const auto ch = static_cast<char>(message & 0xff);
    const int page = std::max<int>(visible_rows(), 1);
    std::optional<Selection> chosen;
    if (ch == 0x0d || ch == 0x03) { // Return or Enter
        chosen = list_.current();
    } else if (ch == 0x1b) { // Escape
        close();
        return std::nullopt;
    } else if (code == 0x7e) {
        list_.move(-1);
    } else if (code == 0x7d) {
        list_.move(1);
    } else if (code == 0x74) {
        list_.move(-page);
    } else if (code == 0x79) {
        list_.move(page);
    } else if (ch == 0x09) {
        list_.next_filter();
    } else if (ch == 0x08 || ch == 0x7f) {
        list_.erase();
    } else {
        list_.type(ch);
    }
    draw();
    return chosen;
}

std::optional<Selection> FindPlacesWindow::mouse_down(Point local, unsigned long when) {
    std::optional<Selection> chosen;
    if (local.v >= 0 && local.v < kTabHeight) {
        const short tab = static_cast<short>(local.h / (kWidth / static_cast<short>(kTabs.size())));
        list_.set_filter(kFilters[static_cast<std::size_t>(std::clamp<short>(tab, 0, 2))]);
    } else if (local.v >= list_top()) {
        const auto row = list_.top(static_cast<std::size_t>(visible_rows())) +
                         static_cast<std::size_t>((local.v - list_top()) / row_height());
        if (row < list_.results().size()) {
            const bool twice =
                row == last_row_ && when - last_click_ <= static_cast<unsigned long>(GetDblTime());
            list_.highlight(row);
            last_row_ = row;
            last_click_ = when;
            if (twice)
                chosen = list_.current();
        }
    }
    draw();
    return chosen;
}
} // namespace globe
