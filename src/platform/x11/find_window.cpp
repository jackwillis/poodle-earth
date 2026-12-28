// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
#include "find_window.hpp"
#include "globe/strings.hpp"
#include "keys.hpp"
#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <algorithm>
#include <array>
#include <cstring>
namespace globe {
namespace {
constexpr int kTabHeight = 22, kFieldTop = 26, kFieldHeight = 22, kPad = 6;
constexpr std::array<Str, 3> kTabs = {Str::FindAll, Str::FindCountries, Str::FindCities};
constexpr std::array<FindFilter, 3> kFilters = {FindFilter::All, FindFilter::Countries,
                                                FindFilter::Cities};
constexpr FindFilter next_filter(FindFilter filter) {
    return kFilters[(static_cast<std::size_t>(filter) + 1) % kFilters.size()];
}
template <typename Message> std::optional<Msg> as_msg(const std::optional<Message>& message) {
    return message ? std::optional<Msg>(*message) : std::nullopt;
}
} // namespace

FindPlacesWindow::FindPlacesWindow(Display* display, const Countries* countries,
                                   const Places* places)
    : display_(display), countries_(countries), places_(places),
      storage_(find_capacity(countries, places)), list_(countries, places, storage_) {}

FindPlacesWindow::~FindPlacesWindow() {
    if (gc_)
        XFreeGC(display_, gc_);
    if (window_)
        XDestroyWindow(display_, window_);
}

void FindPlacesWindow::attach(Window owner, Atom wm_delete, int x, int y) {
    if (window_)
        return;
    wm_delete_ = wm_delete;
    const auto screen = DefaultScreen(display_);
    window_ = XCreateSimpleWindow(display_, RootWindow(display_, screen), x, y, kWidth, kHeight, 1,
                                  BlackPixel(display_, screen), WhitePixel(display_, screen));
    XStoreName(display_, window_, "Poodle Earth find");
    XSetTransientForHint(display_, window_, owner);
    const Atom kind = XInternAtom(display_, "_NET_WM_WINDOW_TYPE_UTILITY", False);
    XChangeProperty(display_, window_, XInternAtom(display_, "_NET_WM_WINDOW_TYPE", False), XA_ATOM,
                    32, PropModeReplace, reinterpret_cast<const unsigned char*>(&kind), 1);
    XSetWMProtocols(display_, window_, &wm_delete_, 1);
    XSelectInput(display_, window_, ExposureMask | ButtonPressMask | KeyPressMask);
    gc_ = XCreateGC(display_, window_, 0, nullptr);
    if (font_)
        XSetFont(display_, gc_, font_->fid);
}

void FindPlacesWindow::follow(const FindSession& session, bool forward) {
    if (!window_)
        return;
    list_.follow(session);
    if (!session.open)
        close();
    else if (forward || !open_)
        open();
    else
        draw();
}

void FindPlacesWindow::open() {
    XMapRaised(display_, window_);
    open_ = true;
    wants_focus_ = true; // taken once the window can be seen: see take_focus()
    claims_keys_ = true;
    take_focus();
    draw();
}

// Typing goes to Find as soon as it opens. Without this, a window manager that leaves the focus
// where it was (or gives it to the window under the pointer) sends the name to the globe, where
// its letters are shortcuts. X refuses the focus for a window that is not viewable
// yet, so an opening window asks again at its first Expose.
void FindPlacesWindow::take_focus() {
    XWindowAttributes attributes{};
    if (!wants_focus_ || XGetWindowAttributes(display_, window_, &attributes) == 0 ||
        attributes.map_state != IsViewable)
        return;
    focus_request_ = NextRequest(display_);
    XSetInputFocus(display_, window_, RevertToParent, CurrentTime);
    wants_focus_ = false;
}

// A key pressed after Find was asked for, but before the server gave it the focus, is still sent
// to the globe or the toolbar. The reader meant it for Find. An event carries the serial of the
// last request the server had processed, so a key older than the focus request is such a key.
bool FindPlacesWindow::typed_for_find(const XEvent& e) const {
    return e.type == KeyPress && open_ && claims_keys_ &&
           (wants_focus_ || e.xkey.serial < focus_request_);
}

void FindPlacesWindow::close() {
    if (!open_)
        return;
    XUnmapWindow(display_, window_);
    open_ = false;
    wants_focus_ = false;
}

void FindPlacesWindow::set_font(XFontStruct* font) {
    font_ = font;
    if (gc_ && font_) {
        XSetFont(display_, gc_, font_->fid);
        if (open_)
            draw();
    }
}

int FindPlacesWindow::row_height() const {
    return font_ ? font_->ascent + font_->descent + 4 : 16;
}
int FindPlacesWindow::list_top() const {
    return kFieldTop + kFieldHeight + 6;
}
std::size_t FindPlacesWindow::visible_rows() const {
    const int rows = (kHeight - list_top() - kPad) / row_height();
    return rows > 0 ? static_cast<std::size_t>(rows) : 0;
}

void FindPlacesWindow::draw() {
    if (!window_ || !open_)
        return;
    const auto screen = DefaultScreen(display_);
    const auto black = BlackPixel(display_, screen), white = WhitePixel(display_, screen);
    const int ascent = font_ ? font_->ascent : 11;
    const auto text = [&](int x, int y, std::string_view s) {
        XDrawString(display_, window_, gc_, x, y, s.data(), static_cast<int>(s.size()));
    };
    XSetForeground(display_, gc_, white);
    XFillRectangle(display_, window_, gc_, 0, 0, kWidth, kHeight);
    // The filter row: the current one is drawn inverted.
    const int tab_width = kWidth / static_cast<int>(kTabs.size());
    for (std::size_t i = 0; i < kTabs.size(); ++i) {
        const int x = static_cast<int>(i) * tab_width;
        const bool current = kFilters[i] == list_.filter();
        XSetForeground(display_, gc_, current ? black : white);
        XFillRectangle(display_, window_, gc_, x, 0, static_cast<unsigned>(tab_width), kTabHeight);
        XSetForeground(display_, gc_, current ? white : black);
        text(x + kPad, ascent + 4, tr(kTabs[i]));
        XSetForeground(display_, gc_, black);
        XDrawRectangle(display_, window_, gc_, x, 0, static_cast<unsigned>(tab_width - 1),
                       kTabHeight);
    }
    // The query field, with a caret; the hint while it is empty.
    XSetForeground(display_, gc_, black);
    XDrawRectangle(display_, window_, gc_, kPad - 2, kFieldTop, kWidth - 2 * kPad + 3,
                   kFieldHeight);
    const int baseline = kFieldTop + kFieldHeight - 6;
    const auto query = list_.query();
    if (query.empty()) {
        text(kPad + 2, baseline, tr(Str::FindHint));
    } else {
        text(kPad + 2, baseline, query);
        const int caret = kPad + 2 +
                          (font_ ? XTextWidth(font_, query.data(), static_cast<int>(query.size()))
                                 : static_cast<int>(query.size()) * 6);
        XDrawLine(display_, window_, gc_, caret + 1, kFieldTop + 3, caret + 1,
                  kFieldTop + kFieldHeight - 3);
    }
    // The results, or the no-match message wrapped at spaces.
    const auto results = list_.results();
    const int step = row_height();
    std::array<char, 128> row{};
    if (results.empty()) {
        const auto none = find_none_text(query, countries_, places_, row);
        int y = list_top() + ascent;
        std::size_t start = 0;
        while (start < none.size() && y < kHeight - kPad) {
            std::size_t fit = start;
            for (std::size_t i = start; i <= none.size(); ++i) {
                if (i != none.size() && none[i] != ' ')
                    continue;
                const auto width =
                    font_ ? XTextWidth(font_, none.data() + start, static_cast<int>(i - start))
                          : static_cast<int>(i - start) * 6;
                if (width > kWidth - 2 * kPad && fit != start)
                    break;
                fit = i;
            }
            const std::size_t end = fit == start ? none.size() : fit;
            text(kPad, y, none.substr(start, end - start));
            start = end + 1;
            y += step;
        }
        return;
    }
    const auto rows = visible_rows();
    const auto top = list_.top(rows);
    for (std::size_t i = 0; i < rows && top + i < results.size(); ++i) {
        const int y = list_top() + static_cast<int>(i) * step;
        const bool lit = top + i == list_.highlighted();
        if (lit) {
            XSetForeground(display_, gc_, black);
            XFillRectangle(display_, window_, gc_, 2, y, kWidth - 4, static_cast<unsigned>(step));
        }
        XSetForeground(display_, gc_, lit ? white : black);
        text(kPad, y + ascent + 2, find_row_text(results[top + i], countries_, places_, row));
    }
}

FindPlacesWindow::Result FindPlacesWindow::handle(const XEvent& e, std::uint64_t now) {
    Result r;
    if (!window_)
        return r;
    if (e.xany.window != window_ && !typed_for_find(e)) {
        if (e.type == ButtonPress && e.xbutton.button == Button1)
            claims_keys_ = false; // the reader went back to the globe
        return r;
    }
    r.handled = true;
    if (e.type == Expose) {
        take_focus();
        if (e.xexpose.count == 0)
            draw();
    } else if (e.type == ClientMessage && static_cast<Atom>(e.xclient.data.l[0]) == wm_delete_) {
        r.msg = SetShown{Shown::Find, false};
    } else if (e.type == KeyPress) {
        // As on the globe, a key with Control, Alt or Super is not the plain key: it must not
        // choose a place or close Find. Control-Q is taken before this, for every window.
        if (has_command_modifier(e.xkey.state))
            return r;
        XKeyEvent key = e.xkey;
        char buf[8];
        KeySym sym = NoSymbol;
        const int n = XLookupString(&key, buf, sizeof buf, &sym, nullptr);
        const auto rows = static_cast<int>(std::max<std::size_t>(visible_rows(), 1));
        if (sym == XK_Return || sym == XK_KP_Enter) {
            r.msg = as_msg(list_.choose(now));
        } else if (sym == XK_Escape) {
            r.msg = SetShown{Shown::Find, false};
        } else if (sym == XK_Up || sym == XK_KP_Up) {
            r.msg = as_msg(list_.by_rows(-1));
        } else if (sym == XK_Down || sym == XK_KP_Down) {
            r.msg = as_msg(list_.by_rows(1));
        } else if (sym == XK_Prior || sym == XK_KP_Prior) {
            r.msg = as_msg(list_.by_rows(-rows));
        } else if (sym == XK_Next || sym == XK_KP_Next) {
            r.msg = as_msg(list_.by_rows(rows));
        } else if (sym == XK_Tab || sym == XK_ISO_Left_Tab) {
            r.msg = SetFindFilter{next_filter(list_.filter())};
        } else if (sym == XK_BackSpace || sym == XK_Delete) {
            FindText text(list_.query());
            text.erase_last();
            r.msg = SetFindText{text};
        } else if (n == 1) {
            FindText text(list_.query());
            if (text.append(buf[0]))
                r.msg = SetFindText{text};
        }
    } else if (e.type == ButtonPress) {
        const int x = e.xbutton.x, y = e.xbutton.y;
        if (e.xbutton.button == Button4 || e.xbutton.button == Button5) {
            // Which rows are drawn is this window's business. The highlight stays on a drawn row,
            // and that the model is told.
            const auto before = list_.highlighted();
            list_.scroll(e.xbutton.button == Button4 ? -3 : 3, visible_rows());
            if (list_.highlighted() != before)
                r.msg = as_msg(list_.to_row(list_.highlighted()));
        } else if (e.xbutton.button == Button1 && y < kTabHeight) {
            const int tab = std::clamp(x / (kWidth / static_cast<int>(kTabs.size())), 0,
                                       static_cast<int>(kTabs.size()) - 1);
            r.msg = SetFindFilter{kFilters[static_cast<std::size_t>(tab)]};
        } else if (e.xbutton.button == Button1 && y >= list_top()) {
            const auto row = list_.top(visible_rows()) +
                             static_cast<std::size_t>((y - list_top()) / row_height());
            if (row < list_.results().size()) {
                const bool twice = row == last_row_ && e.xbutton.time - last_click_ <=
                                                           static_cast<Time>(kDoubleClickMs);
                list_.highlight(row);
                last_row_ = row;
                last_click_ = e.xbutton.time;
                r.msg = twice ? as_msg(list_.choose(now)) : as_msg(list_.to_row(row));
            }
        }
        draw();
    }
    return r;
}
} // namespace globe
