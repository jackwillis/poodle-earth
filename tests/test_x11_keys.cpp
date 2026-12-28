// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// What a key press does, and what it must not do: nothing quits by accident, Escape backs out of
// one thing at a time, and a key pressed with Control, Alt or Super is not the plain key. The
// adapter is compiled in-process as in test_x11_find; events pass through a real server.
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

void check_shortcut_char() {
    CHECK(shortcut_char(XK_question, XK_slash, ShiftMask) == '?');   // US
    CHECK(shortcut_char(XK_question, XK_ssharp, ShiftMask) == '?');  // German
    CHECK(shortcut_char(XK_slash, XK_7, ShiftMask) == '/');          // German
    CHECK(shortcut_char(XK_G, XK_g, LockMask) == 'G');               // Caps Lock
    CHECK(shortcut_char(XK_g, XK_g, Mod2Mask) == 'g');               // Num Lock
    CHECK(shortcut_char(XK_underscore, XK_minus, ShiftMask) == '-'); // zooming with Shift held
    CHECK(shortcut_char(XK_KP_Add, XK_KP_Add, 0) == '+');
    CHECK(shortcut_char(XK_KP_Subtract, XK_KP_Subtract, 0) == '-');
    CHECK(shortcut_char(XK_Escape, XK_Escape, 0) == 27);
    CHECK(shortcut_char(XK_Cyrillic_a, XK_f, 0) == 'f');  // a second, Russian layout
    CHECK(shortcut_char(XK_nacute, XK_n, Mod5Mask) == 0); // Polish AltGr-N is a letter
    CHECK(shortcut_char(XK_mu, XK_m, Mod5Mask) == 0);     // German AltGr-M
    CHECK(shortcut_char(XK_F5, XK_F5, 0) == 0);
    for (const unsigned modifier : {ControlMask, Mod1Mask, Mod4Mask})
        for (const KeySym key : {XK_b, XK_q, XK_Escape, XK_KP_Add})
            CHECK(shortcut_char(key, key, modifier) == 0);
    CHECK(is_control_key(XK_q, ControlMask, XK_q));
    CHECK(is_control_key(XK_q, ControlMask | LockMask | Mod2Mask, XK_q));
    for (const unsigned state :
         {0U, unsigned{ShiftMask}, unsigned{Mod1Mask}, unsigned{Mod4Mask},
          unsigned{ControlMask | Mod1Mask}, unsigned{ControlMask | ShiftMask}})
        CHECK(!is_control_key(XK_q, state, XK_q));
}

bool same_view(const Camera& a, const Camera& b) {
    return same_orientation(a, b) && a.radius_px == b.radius_px;
}

// Sends one key through the server and handles all that follows. Returns whether the program
// would quit.
bool press(App& app, Window w, KeySym sym, unsigned state = 0) {
    XEvent e{};
    e.xkey.type = KeyPress;
    e.xkey.display = app.dpy_;
    e.xkey.window = w;
    e.xkey.state = state;
    e.xkey.keycode = XKeysymToKeycode(app.dpy_, sym);
    CHECK(e.xkey.keycode != 0);
    XSendEvent(app.dpy_, w, False, KeyPressMask, &e);
    bool quit = false;
    XSync(app.dpy_, False);
    while (XPending(app.dpy_) > 0) {
        XEvent ev{};
        XNextEvent(app.dpy_, &ev);
        quit = app.handle(ev) || quit;
    }
    return quit;
}

// With Control, Alt or Super no key does its plain work in Find: none types, erases, moves the
// highlight, changes the filter, chooses the place or closes Find.
bool modified_keys_do_nothing_in_find(App& app) {
    const auto& list = app.find_->list();
    const std::string query{list.query()};
    const auto highlight = list.highlighted();
    const auto filter = list.filter();
    const Selection chosen = app.model_.selection;
    const Camera view = app.model_.camera;
    bool nothing = true;
    for (const unsigned modifier : {ControlMask, Mod1Mask, Mod4Mask, ControlMask | Mod1Mask})
        for (const KeySym key : {XK_Return, XK_KP_Enter, XK_Escape, XK_Down, XK_Up, XK_Next,
                                 XK_Prior, XK_Tab, XK_BackSpace, XK_Delete, XK_b}) {
            const bool same = !press(app, app.find_->window(), key, modifier) &&
                              app.find_->is_open() && list.query() == query &&
                              list.highlighted() == highlight && list.filter() == filter &&
                              app.model_.selection == chosen && same_view(app.model_.camera, view);
            if (!same)
                std::printf("in Find, %s with modifiers %#x did something\n", XKeysymToString(key),
                            modifier);
            nothing = nothing && same;
        }
    return nothing;
}

} // namespace

int main() {
    check_shortcut_char();
    Display* dpy = XOpenDisplay(nullptr);
    if (dpy == nullptr)
        return 2;
    const auto atlas = Atlas::parse(kEmbeddedAtlasData, kEmbeddedAtlasSize);
    const auto scene = atlas ? Scene::create(*atlas) : std::nullopt;
    ElevationPacks packs;
    if (!scene || !packs.initialize(kEmbeddedElevationData, kEmbeddedElevationSize))
        return 2;
    Options opt;
    opt.width = 320;
    opt.height = 240;
    App app(dpy, *scene, packs, opt);
    CHECK(app.init());
    const Window globe = app.win_, toolbar = app.toolbar_, find = app.find_->window();
    CHECK(!press(app, globe, XK_h) && app.model_.information.controls); // control: keys arrive
    CHECK(!press(app, globe, XK_h) && !app.model_.information.controls);

    for (const Window w : {globe, toolbar}) {
        // `?` is Help and `/` is Find, though they share a key here.
        CHECK(!press(app, w, XK_slash, ShiftMask));
        CHECK(app.model_.information.controls && !app.find_->is_open());
        CHECK(!press(app, w, XK_Escape) && !app.model_.information.controls);
        // Plain q is no key, and an idle Escape does nothing.
        const Camera camera = app.model_.camera;
        CHECK(!press(app, w, XK_q) && !press(app, w, XK_q, ShiftMask));
        CHECK(!press(app, w, XK_Escape) && !press(app, w, XK_Escape));
        // Neither a letter nor an arrow acts with Control, Alt or Super.
        const bool borders = app.model_.layers.borders;
        for (const unsigned modifier : {ControlMask, Mod1Mask, Mod4Mask}) {
            CHECK(!press(app, w, XK_b, modifier) && app.model_.layers.borders == borders);
            CHECK(!press(app, w, XK_f, modifier) && !app.find_->is_open());
            CHECK(!press(app, w, XK_m, modifier) && !app.model_.view.measuring);
            CHECK(!press(app, w, XK_Left, modifier) && same_view(app.model_.camera, camera));
            if (modifier != ControlMask)
                CHECK(!press(app, w, XK_q, modifier));
        }
        CHECK(!press(app, w, XK_b) && app.model_.layers.borders != borders);
        CHECK(!press(app, w, XK_b, LockMask) && app.model_.layers.borders == borders);
        CHECK(!press(app, w, XK_Left) && !(same_view(app.model_.camera, camera)));
        CHECK(!press(app, w, XK_Right));
        // Escape hides Help first and stops measuring second.
        CHECK(!press(app, w, XK_m) && app.model_.view.measuring);
        CHECK(!press(app, w, XK_h) && app.model_.information.controls);
        CHECK(!press(app, w, XK_Escape) && !app.model_.information.controls &&
              app.model_.view.measuring);
        CHECK(!press(app, w, XK_Escape) && !app.model_.view.measuring);
    }

    // In Find, letters are text, Escape closes Find only, and modified letters type nothing.
    CHECK(!press(app, globe, XK_f) && app.find_->is_open());
    CHECK(!press(app, find, XK_Next) && app.find_->list().highlighted() > 0); // room to move
    CHECK(modified_keys_do_nothing_in_find(app));
    CHECK(!press(app, find, XK_Prior) && app.find_->list().highlighted() == 0);
    for (const KeySym letter : {XK_q, XK_a, XK_t, XK_a, XK_r})
        CHECK(!press(app, find, letter));
    CHECK(app.find_->list().query() == "qatar");
    CHECK(modified_keys_do_nothing_in_find(app));
    // Caps Lock and Num Lock are not such modifiers, and the plain keys still work.
    CHECK(!press(app, find, XK_BackSpace, LockMask | Mod2Mask));
    CHECK(app.find_->list().query() == "qata");
    CHECK(!press(app, find, XK_r) && app.find_->list().query() == "qatar");
    CHECK(!press(app, find, XK_Return) && app.info_.card().title == "Qatar");
    CHECK(!press(app, find, XK_Escape) && !app.find_->is_open());

    // An idle Escape keeps the selection, its card and the view.
    const Selection chosen = app.model_.selection;
    const Camera there = app.model_.camera;
    CHECK(chosen.kind != Selection{}.kind);
    CHECK(!press(app, globe, XK_Escape) && app.model_.selection == chosen);
    CHECK(same_view(app.model_.camera, there) && app.info_.card().title == "Qatar");

    // Control-Q quits, from every window.
    CHECK(press(app, globe, XK_q, ControlMask));
    CHECK(press(app, toolbar, XK_q, ControlMask));
    CHECK(!press(app, globe, XK_f) && press(app, find, XK_q, ControlMask));

    std::printf("x11 keys: %d failures\n", test::failures());
    XCloseDisplay(dpy);
    return test::failures() ? 1 : 0;
}
// NOLINTEND(bugprone-unchecked-optional-access)
