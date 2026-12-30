// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// A name typed before the server has given Find the focus (#393). Those keys are still addressed to
// the globe, where letters are shortcuts. test_x11_find drains the queue after every
// key, so it cannot see this. The adapter is compiled in-process as in test_x11_find.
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

// Queues a key as the server would address it; handles nothing.
void queue_key(App& app, Window w, KeySym sym, unsigned state = 0) {
    XEvent e{};
    e.xkey.type = KeyPress;
    e.xkey.display = app.dpy_;
    e.xkey.window = w;
    e.xkey.state = state;
    e.xkey.keycode = XKeysymToKeycode(app.dpy_, sym);
    XSendEvent(app.dpy_, w, False, KeyPressMask, &e);
}
void queue_text(App& app, Window w, const char* text) {
    for (const char* c = text; *c; ++c)
        queue_key(app, w, static_cast<KeySym>(*c));
}
void queue_click(App& app, Window w) {
    XEvent e{};
    e.xbutton.type = ButtonPress;
    e.xbutton.display = app.dpy_;
    e.xbutton.window = w;
    e.xbutton.button = Button1;
    e.xbutton.x = 160;
    e.xbutton.y = 120;
    XSendEvent(app.dpy_, w, False, ButtonPressMask, &e);
}
// Handles what is queued, as the program's loop does. Returns whether the program would quit.
bool drain(App& app) {
    bool quit = false;
    XSync(app.dpy_, False);
    while (XPending(app.dpy_) > 0) {
        XEvent ev{};
        XNextEvent(app.dpy_, &ev);
        quit = app.handle(ev) || quit;
    }
    return quit;
}
bool find_has_focus(App& app) {
    Window window = None;
    int revert = 0;
    XGetInputFocus(app.dpy_, &window, &revert);
    return window == app.find_->window();
}
std::string_view query(const App& app) {
    return app.find_->list().query();
}

} // namespace

int main() {
    Display* dpy = XOpenDisplay(nullptr);
    Display* manager = XOpenDisplay(nullptr);
    if (dpy == nullptr || manager == nullptr)
        return 2;
    const auto atlas = Atlas::parse(kEmbeddedAtlasData, kEmbeddedAtlasSize);
    const auto scene = atlas ? Scene::create(*atlas) : std::nullopt;
    ElevationPacks packs;
    if (!scene || !packs.initialize(kEmbeddedElevationData, kEmbeddedElevationSize))
        return 2;
    Options opt;
    opt.width = 320;
    opt.height = 240;
    {
        // The whole name is waiting behind `f`. It goes to Find, and nothing quits.
        App app(dpy, *scene, packs, opt);
        CHECK(app.init());
        CHECK(!drain(app));
        queue_text(app, app.win_, "fqatar");
        CHECK(!drain(app));
        CHECK(app.find_->is_open() && query(app) == "qatar");
        CHECK(find_has_focus(app));
        // Keys sent to the globe after that are its shortcuts again.
        queue_text(app, app.win_, "h");
        CHECK(!drain(app));
        CHECK(app.model_.information.controls && query(app) == "qatar");
        queue_text(app, app.win_, "q"); // no shortcut
        CHECK(!drain(app));
        CHECK(query(app) == "qatar");
    }
    {
        // Return at the end of a waiting name chooses it. The toolbar's keys are the same.
        App app(dpy, *scene, packs, opt);
        CHECK(app.init());
        CHECK(!drain(app));
        queue_text(app, app.toolbar_, "fqatar");
        queue_key(app, app.toolbar_, XK_Return);
        CHECK(!drain(app));
        CHECK(app.info_.card().title == "Qatar");
    }
    {
        // The same keys with Alt or Control choose nothing, erase nothing and leave Find open.
        App app(dpy, *scene, packs, opt);
        CHECK(app.init());
        CHECK(!drain(app));
        queue_text(app, app.win_, "fqatar");
        queue_key(app, app.win_, XK_Return, Mod1Mask);
        queue_key(app, app.win_, XK_BackSpace, ControlMask);
        queue_key(app, app.win_, XK_Escape, ControlMask);
        CHECK(!drain(app));
        CHECK(app.find_->is_open() && query(app) == "qatar");
        CHECK(app.model_.selection == Selection{});
    }
    {
        // Escape closes Find, and a click returns to the globe: the next key is the globe's.
        App app(dpy, *scene, packs, opt);
        CHECK(app.init());
        CHECK(!drain(app));
        queue_text(app, app.win_, "f");
        queue_key(app, app.win_, XK_Escape);
        queue_text(app, app.win_, "h");
        CHECK(!drain(app));
        CHECK(!app.find_->is_open() && app.model_.information.controls);
        queue_text(app, app.win_, "f");
        queue_click(app, app.win_);
        queue_text(app, app.win_, "h");
        CHECK(!drain(app));
        CHECK(app.find_->is_open() && query(app).empty() && !app.model_.information.controls);
    }
    {
        // A window manager that takes its time: the window cannot be seen, so Find cannot ask for
        // the focus yet.
        App app(dpy, *scene, packs, opt);
        CHECK(app.init());
        CHECK(!drain(app));
        XSelectInput(manager, DefaultRootWindow(manager), SubstructureRedirectMask);
        XSync(manager, False);
        queue_text(app, app.win_, "f");
        CHECK(!drain(app));
        CHECK(app.find_->is_open() && !find_has_focus(app));
        queue_text(app, app.win_, "qa");
        CHECK(!drain(app));
        CHECK(query(app) == "qa");
        XMapWindow(manager, app.find_->window());
        XSync(manager, False);
        queue_text(app, app.win_, "tar"); // before Find has seen that it is shown
        CHECK(!drain(app));
        CHECK(find_has_focus(app) && query(app) == "qatar");
        XSelectInput(manager, DefaultRootWindow(manager), NoEventMask);
        XSync(manager, False);
    }
    XCloseDisplay(manager);
    XCloseDisplay(dpy);
    std::printf("x11 find typing: %d failures\n", test::failures());
    return test::failures() ? 1 : 0;
}
// NOLINTEND(bugprone-unchecked-optional-access)
