// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// Find and Index on X11 (#393): the real adapter's event handler, driven with real X key, button
// and close events sent to the Find window. Opening, typing, the filter, choosing by Return and by
// double-click (selection, card, centring at the same zoom), Escape, and the close box (closes
// Find, does not quit). The adapter is compiled in-process as in test_x11_approved_repaint; the
// private members are opened with a test-only `#define private public`.
#include <X11/Xatom.h>

#define main x11_program_main
#define private public
// NOLINTNEXTLINE(bugprone-suspicious-include)
#include "../src/platform/x11/main.cpp"
#undef private
#undef main
#include "check.hpp"

// The harness reads members only after init() created them.
// NOLINTBEGIN(bugprone-unchecked-optional-access)
namespace {

// Delivers every queued event through the application, as its loop does; none may quit.
void drain(App& app) {
    XSync(app.dpy_, False);
    while (XPending(app.dpy_) > 0) {
        XEvent ev{};
        XNextEvent(app.dpy_, &ev);
        CHECK(!app.handle(ev));
    }
}
void key(App& app, Window w, KeySym sym, unsigned state = 0) {
    XEvent e{};
    e.xkey.type = KeyPress;
    e.xkey.display = app.dpy_;
    e.xkey.window = w;
    e.xkey.state = state;
    e.xkey.keycode = XKeysymToKeycode(app.dpy_, sym);
    XSendEvent(app.dpy_, w, False, KeyPressMask, &e);
    drain(app);
}
void type(App& app, Window w, const char* text) {
    for (const char* c = text; *c; ++c) {
        if (*c == ' ')
            key(app, w, XK_space);
        else
            key(app, w, static_cast<KeySym>(*c));
    }
}
void click(App& app, Window w, int x, int y, Time time) {
    XEvent e{};
    e.xbutton.type = ButtonPress;
    e.xbutton.display = app.dpy_;
    e.xbutton.window = w;
    e.xbutton.button = Button1;
    e.xbutton.x = x;
    e.xbutton.y = y;
    e.xbutton.time = time;
    XSendEvent(app.dpy_, w, False, ButtonPressMask, &e);
    drain(app);
}
// The window the server sends the reader's typing to.
Window focused(App& app) {
    Window window = None;
    int revert = 0;
    XGetInputFocus(app.dpy_, &window, &revert);
    return window;
}
std::string_view name_of(const App& app, Selection s) {
    return s.kind == Selection::Kind::Country ? app.countries_->name(s.index)
                                              : app.places_->name(s.index);
}
// Pixels of the Find window that are not white: something was drawn there.
std::size_t inked(App& app) {
    XSync(app.dpy_, False);
    auto* image = XGetImage(app.dpy_, app.find_->window(), 0, 0, FindPlacesWindow::kWidth,
                            FindPlacesWindow::kHeight, AllPlanes, ZPixmap);
    CHECK(image);
    if (!image)
        return 0;
    const auto white = WhitePixel(app.dpy_, DefaultScreen(app.dpy_));
    std::size_t n = 0;
    for (int y = 0; y < FindPlacesWindow::kHeight; ++y)
        for (int x = 0; x < FindPlacesWindow::kWidth; ++x)
            n += XGetPixel(image, x, y) != white ? 1 : 0;
    XDestroyImage(image);
    return n;
}

} // namespace

int main() {
    auto* display = XOpenDisplay(nullptr);
    if (display == nullptr)
        return 2;
    const auto atlas = Atlas::parse(kEmbeddedAtlasData, kEmbeddedAtlasSize);
    const auto scene = atlas ? Scene::create(*atlas) : std::nullopt;
    ElevationPacks packs;
    if (!scene || !packs.initialize(kEmbeddedElevationData, kEmbeddedElevationSize))
        return 2;
    Options options;
    options.width = 320;
    options.height = 240;
    {
        App app(display, *scene, packs, options);
        CHECK(app.init());
        drain(app);
        CHECK(app.find_ && !app.find_->is_open());

        // `f` on the globe window opens Find, showing the index.
        key(app, app.win_, XK_f);
        CHECK(app.find_->is_open());
        const Window find = app.find_->window();
        XWindowAttributes attributes{};
        XGetWindowAttributes(app.dpy_, find, &attributes);
        CHECK(attributes.map_state == IsViewable);
        // Typing goes there without a click: on the globe the same letters are shortcuts, and `q`
        // quits.
        CHECK(focused(app) == find);
        CHECK(app.find_->list().results().size() == 500);
        const auto index_ink = inked(app);
        CHECK(index_ink > 0);

        // Typing narrows the list; the window shows it.
        type(app, find, "mexico");
        CHECK(app.find_->list().query() == "mexico");
        CHECK(name_of(app, *app.find_->list().current()) == "Mexico");
        key(app, find, XK_Down);
        CHECK(name_of(app, *app.find_->list().current()) == "Mexico City");
        CHECK(inked(app) > 0 && inked(app) != index_ink);

        // Return chooses: selected, card shown, centred at the same zoom, a new view to settle.
        const auto radius = app.model_.camera.radius_px;
        const auto generation = app.model_.generation;
        const auto city = *app.find_->list().current();
        key(app, find, XK_Return);
        CHECK(app.model_.selection == city);
        CHECK(app.info_.card().title == "Mexico City");
        CHECK(app.model_.camera.radius_px == radius);
        CHECK(app.model_.generation == generation + 1);
        const auto anchor = app.places_->point(city.index);
        const auto centre = center_of(app.model_.camera);
        CHECK(std::fabs(centre.lat_deg - anchor.lat_deg) < 1e-9);
        CHECK(std::fabs(centre.lon_deg - anchor.lon_deg) < 1e-9);
        CHECK(app.finds_chosen_ == 1);
        CHECK(app.find_->is_open()); // Find stays open for the next search

        // The filter: Tab cycles to Countries; Mexico City is gone, Mexico stays.
        key(app, find, XK_Tab);
        CHECK(app.find_->list().filter() == FindFilter::Countries);
        for (const auto& s : app.find_->list().results())
            CHECK(s.kind == Selection::Kind::Country);
        key(app, find, XK_Tab);
        key(app, find, XK_Tab);
        CHECK(app.find_->list().filter() == FindFilter::All);

        // Erasing and a fresh query; a double-click on the first row chooses a country.
        for (int i = 0; i < 6; ++i)
            key(app, find, XK_BackSpace);
        CHECK(app.find_->list().query().empty());
        type(app, find, "peru");
        const int first_row_y = app.find_->list_top() + 4;
        const Time t = 100000;
        click(app, find, 30, first_row_y, t);
        CHECK(app.model_.selection == city); // one click only highlights
        click(app, find, 30, first_row_y, t + 200);
        CHECK(app.model_.selection.kind == Selection::Kind::Country);
        CHECK(name_of(app, app.model_.selection) == "Peru");
        CHECK(app.info_.card().title == "Peru");
        CHECK(focused_country(app.model_.selection).has_value());

        // An absent name shows the plain message, and Return chooses nothing.
        for (int i = 0; i < 4; ++i)
            key(app, find, XK_BackSpace);
        type(app, find, "madison");
        CHECK(app.find_->list().results().empty());
        const auto selection = app.model_.selection;
        key(app, find, XK_Return);
        CHECK(app.model_.selection == selection);
        CHECK(inked(app) > 0); // the message is drawn

        // Escape closes Find; `/` reopens it with the last query.
        key(app, find, XK_Escape);
        CHECK(!app.find_->is_open());
        CHECK(focused(app) != find);
        key(app, app.win_, XK_slash);
        CHECK(app.find_->is_open() && app.find_->list().query() == "madison");
        CHECK(focused(app) == find);
        // Asked for again while open, it takes the focus back.
        XSetInputFocus(app.dpy_, app.win_, RevertToParent, CurrentTime);
        key(app, app.win_, XK_f);
        CHECK(focused(app) == find);

        // The window manager's close box closes Find and does not quit the program.
        XEvent close{};
        close.xclient.type = ClientMessage;
        close.xclient.display = app.dpy_;
        close.xclient.window = find;
        close.xclient.message_type = XInternAtom(app.dpy_, "WM_PROTOCOLS", False);
        close.xclient.format = 32;
        close.xclient.data.l[0] = static_cast<long>(app.wm_delete_);
        XSendEvent(app.dpy_, find, False, NoEventMask, &close);
        drain(app); // CHECKs that handle() did not ask to quit
        CHECK(!app.find_->is_open());

        // The model decides (#114): the messages of a trace alone open Find, search, choose and
        // show the card, as the reader's own keys do.
        const auto trace = [&](const std::string& line) {
            const auto msg = parse_message(line);
            CHECK(msg && !app.apply(*msg));
        };
        trace("show find on");
        trace("filter all");
        trace("query new%20zealand");
        CHECK(app.find_->is_open() && app.find_->list().query() == "new zealand");
        const auto found = app.find_->list().current();
        CHECK(found && name_of(app, *found) == "New Zealand");
        if (found)
            app.apply(*app.find_->list().choose(monotonic_ns() / 1000000ULL));
        CHECK(app.info_.card().title == "New Zealand");
        trace("picked none");
        CHECK(app.info_.card().title == "Selection");
        CHECK(found.has_value());
        trace("picked country " + std::to_string(found ? found->index : 0));
        CHECK(app.info_.card().title == "New Zealand");

        // Searching, moving and closing are not work for the globe, even in the middle of a
        // refinement or a held drag.
        std::uint64_t now = monotonic_ns() / 1000000ULL;
        for (int i = 0; i < 3 && !app.runner_.active(); ++i)
            app.apply(Tick{now += 400});
        app.need_redraw_ = false;
        CHECK(app.runner_.active());
        for (const bool held : {false, true}) {
            if (held) {
                app.apply(PointerDown{now += 1000, 100, 100});
                app.apply(PointerMove{now += 10, 130, 100});
                app.present();
                app.need_redraw_ = false;
                for (int i = 0; i < 3 && !app.runner_.active(); ++i)
                    app.apply(Tick{now += 400});
                CHECK(presentation_held(app.model_) && app.runner_.active());
            }
            const auto uploads = app.t_.pack_ms.size();
            const auto before = app.model_.generation;
            const auto wake = app.wake_at_ms_;
            const auto* job = app.runner_.job();
            key(app, find, XK_BackSpace);
            type(app, find, "x");
            key(app, find, XK_Tab);
            key(app, find, XK_Down);
            key(app, find, XK_Escape);
            CHECK(!app.find_->is_open());
            trace("show find on");
            CHECK(app.t_.pack_ms.size() == uploads && app.model_.generation == before &&
                  app.wake_at_ms_ == wake && app.runner_.job() == job && app.runner_.active() &&
                  !app.need_redraw_);
        }
        app.apply(PointerUp{now += 10});

        // Closing the controls brings back the card of the place that is still selected.
        key(app, app.win_, XK_h);
        CHECK(app.info_.card().title != "New Zealand" && app.model_.selection == *found);
        key(app, app.win_, XK_Escape);
        CHECK(app.info_.card().title == "New Zealand");

        // A trace hides the sidebar as the I key does (test_x11_resize), and its own record of the
        // answer and of the resize then changes nothing.
        const auto width = app.model_.camera.width;
        trace("show information off");
        CHECK(!app.model_.information.open && !app.model_.information.shown);
        CHECK(app.model_.camera.width == width + StyleWindow::kWidth);
        const auto hidden = app.model_.generation;
        trace("settled information 1 off accepted");
        trace("resize " + std::to_string(width + StyleWindow::kWidth) + " 240");
        CHECK(app.model_.generation == hidden);
        // Choosing a result does not bring it back; the card is right when the reader does.
        trace("filter all");
        trace("query peru");
        app.apply(*app.find_->list().choose(monotonic_ns() / 1000000ULL));
        CHECK(!app.model_.information.shown && app.info_.card().title == "Peru");
        trace("show information on");
        CHECK(app.model_.information.shown && app.model_.camera.width == width);
    } // the App and its windows go before the display

    XCloseDisplay(display);
    std::printf("x11 find: %d failures\n", test::failures());
    return test::failures() ? 1 : 0;
}
// NOLINTEND(bugprone-unchecked-optional-access)
