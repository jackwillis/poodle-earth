// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// Drive the real adapter with queued delivered events. Inject dwell age, not wall-clock sleeps.
// This covers coalescing and invalidation; the separate external test checks normal timed display.
// Like test_x11_approved_repaint, open private members only after preincluding library headers.
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/cursorfont.h>
#include <X11/keysym.h>
#include <sys/resource.h>
#include <sys/select.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#define main x11_program_main
#define private public
// NOLINTNEXTLINE(bugprone-suspicious-include)
#include "../src/platform/x11/main.cpp"
#undef private
#undef main
#include "check.hpp"

namespace {
constexpr int kWidth = 480, kHeight = 360;

bool drain(App& app) {
    XSync(app.dpy_, False);
    unsigned count = 0;
    while (XPending(app.dpy_) && count++ < 1024) {
        XEvent event{};
        XNextEvent(app.dpy_, &event);
        CHECK(!app.handle(event));
    }
    CHECK(!XPending(app.dpy_));
    return !XPending(app.dpy_);
}
std::uint64_t pixels(App& app) {
    XSync(app.dpy_, False);
    auto* image = XGetImage(app.dpy_, app.win_, 0, 0, kWidth, kHeight, AllPlanes, ZPixmap);
    CHECK(image != nullptr);
    if (!image)
        return 0;
    std::uint64_t hash = 1469598103934665603ULL;
    for (int y = 0; y < kHeight; ++y)
        for (int x = 0; x < kWidth; ++x)
            hash = (hash ^ XGetPixel(image, x, y)) * 1099511628211ULL;
    XDestroyImage(image);
    return hash;
}
XEvent motion(App& app, ScreenPoint at) {
    XEvent event{};
    event.xmotion.type = MotionNotify;
    event.xmotion.display = app.dpy_;
    event.xmotion.window = app.win_;
    event.xmotion.x = static_cast<int>(at.x);
    event.xmotion.y = static_cast<int>(at.y);
    return event;
}
void mature(App& app) {
    const auto now = monotonic_ns() / 1000000ULL;
    CHECK(now >= kHoverDwellMs);
    app.hover_.rest(app.pointer_, now - kHoverDwellMs);
    app.update_hover();
}
void stays_dismissed(App& app) {
    const auto shown = app.tooltips_shown_;
    // Repaint uses upload(); the temporary unavailable path must preserve dismissal as well.
    for (int i = 0; i < 3; ++i) {
        CHECK(!app.apply(Repaint{}));
        app.update_hover();
        CHECK(!app.tip_visible_ && !app.hover_.due_ms());
    }
    XEvent focus{};
    focus.xfocus.type = FocusOut;
    focus.xfocus.display = app.dpy_;
    focus.xfocus.window = app.win_;
    focus.xfocus.mode = NotifyNormal;
    CHECK(!app.handle(focus));
    app.update_hover();
    CHECK(!app.tip_visible_ && !app.hover_.due_ms());
    focus.xfocus.type = FocusIn;
    CHECK(!app.handle(focus));
    app.update_hover();
    CHECK(!app.tip_visible_ && !app.hover_.due_ms());
    CHECK(app.tooltips_shown_ == shown);
}

void run(Display* display, const Scene& scene, ElevationPacks& packs) {
    Options options;
    options.width = kWidth;
    options.height = kHeight;
    App app(display, scene, packs, options);
    const bool initialized = app.init();
    CHECK(initialized);
    if (!initialized || !drain(app))
        return;
    XMoveWindow(display, app.toolbar_, kWidth + StyleWindow::kWidth + 10, 0);
    if (!drain(app))
        return;
    // Fixed accepted view; the test is about input/presentation, not refinement scheduling.
    app.model_.stage = QualityStage::Refine;
    app.model_.refine_active = false;
    app.model_.refine_first = false;
    app.model_.view.city_names = false;
    app.model_.view.country_names = false;
    app.present();
    app.need_redraw_ = false;
    CHECK(app.hover_possible());
    if (!app.places_)
        return;
    const Places& places = *app.places_;
    struct Dot {
        ScreenPoint at;
        std::uint32_t id;
    };
    std::vector<Dot> dots;
    // Expected identities come from the pack and projected marker positions, before any events.
    // Keep only distinct, directly selectable visible dots; no font/layout assumption is needed.
    for (std::uint32_t id = 0; id < places.count(); ++id) {
        const auto v = to_camera_space(app.model_.camera, to_unit_vector(places.point(id)));
        if (v.z <= 0)
            continue;
        auto at = to_screen(app.model_.camera, v);
        at = {std::round(at.x), std::round(at.y)};
        if (at.x < 20 || at.x >= kWidth - 20 || at.y < 20 || at.y >= kHeight - 40 ||
            app.overlays_.place_at(app.model_.camera, at) != id)
            continue;
        if (dots.empty() || std::hypot(at.x - dots.front().at.x, at.y - dots.front().at.y) > 30)
            dots.push_back({at, id});
        if (dots.size() == 2)
            break;
    }
    CHECK(dots.size() == 2);
    if (dots.size() != 2)
        return;
    const auto bare = pixels(app);
    const auto expected = places.name(dots[1].id);
    CHECK(expected != places.name(dots[0].id));
    // XSync ensures both delivered motions are queued before the adapter handles the first.
    for (const auto dot : dots) {
        auto event = motion(app, dot.at);
        CHECK(XSendEvent(display, app.win_, False, PointerMotionMask, &event) != 0);
    }
    XSync(display, False);
    XEvent event{};
    CHECK(XCheckTypedWindowEvent(display, app.win_, MotionNotify, &event));
    CHECK(!app.handle(event));
    std::printf("queued motion first=(%.0f,%.0f) final=(%.0f,%.0f), pointer=(%.0f,%.0f); "
                "expected city=%.*s\n",
                dots[0].at.x, dots[0].at.y, dots[1].at.x, dots[1].at.y, app.pointer_.x,
                app.pointer_.y, static_cast<int>(expected.size()), expected.data());
    CHECK(app.pointer_.x == dots[1].at.x && app.pointer_.y == dots[1].at.y);
    CHECK(!XCheckTypedWindowEvent(display, app.win_, MotionNotify, &event));
    mature(app);
    std::printf("queued hover visible=%d observed=%.*s expected=%.*s\n", app.tip_visible_,
                static_cast<int>(app.tip_name_.size()),
                app.tip_name_.empty() ? "" : app.tip_name_.data(),
                static_cast<int>(expected.size()), expected.data());
    CHECK(app.tip_visible_ && app.tip_name_ == expected);
    CHECK(pixels(app) != bare);

    // Key dismissal survives repaints, frame uploads and loss/restoration of focus.
    XEvent key{};
    key.xkey.type = KeyPress;
    key.xkey.display = display;
    key.xkey.window = app.win_;
    key.xkey.keycode = XKeysymToKeycode(display, XK_Shift_L);
    CHECK(!app.handle(key));
    app.update_hover();
    stays_dismissed(app);
    CHECK(pixels(app) == bare);

    // Real beyond-jitter motion permits another tooltip. A new frame then rearms an ordinary
    // consumed tooltip: preserving every taken state would wrongly suppress the new view.
    event = motion(app, dots[0].at);
    CHECK(!app.handle(event));
    mature(app);
    CHECK(app.tip_visible_ && app.tip_name_ == places.name(dots[0].id));
    app.upload(0, kHeight);
    app.update_hover();
    CHECK(!app.tip_visible_ && app.hover_.due_ms().has_value());

    // Return to the final queued city's marker. The normal button event -> delayed pick -> card
    // path must agree with the earlier hover identity, rather than the first queued city.
    event = motion(app, dots[1].at);
    CHECK(!app.handle(event));
    mature(app);
    CHECK(app.tip_visible_ && app.tip_name_ == expected);
    XEvent button{};
    button.xbutton.display = display;
    button.xbutton.window = app.win_;
    button.xbutton.button = Button1;
    button.xbutton.x = static_cast<int>(dots[1].at.x);
    button.xbutton.y = static_cast<int>(dots[1].at.y);
    button.type = ButtonPress;
    CHECK(!app.handle(button));
    button.type = ButtonRelease;
    CHECK(!app.handle(button));
    CHECK(app.model_.pick_pending);
    CHECK(!app.apply(Tick{app.model_.pick_due_ms}));
    const auto title = app.info_.card().title;
    std::printf("click card observed=%.*s expected=%.*s\n", static_cast<int>(title.size()),
                title.empty() ? "" : title.data(), static_cast<int>(expected.size()),
                expected.data());
    CHECK(title == expected);
    app.update_hover();
    stays_dismissed(app);

    // Departure is an explicit context reset: returning to the same marker can start afresh.
    XEvent leave{};
    leave.xcrossing.type = LeaveNotify;
    leave.xcrossing.display = display;
    leave.xcrossing.window = app.win_;
    CHECK(!app.handle(leave));
    event = motion(app, dots[1].at);
    CHECK(!app.handle(event));
    mature(app);
    CHECK(app.tip_visible_ && app.tip_name_ == expected);
    std::printf("hover state checks complete: %d failures\n", test::failures());
}
} // namespace

int main() {
    Display* display = XOpenDisplay(nullptr);
    if (!display)
        return 2;
    const auto atlas = Atlas::parse(kEmbeddedAtlasData, kEmbeddedAtlasSize);
    const auto scene = atlas ? Scene::create(*atlas) : std::nullopt;
    ElevationPacks packs;
    if (!scene || !packs.initialize(kEmbeddedElevationData, kEmbeddedElevationSize)) {
        XCloseDisplay(display);
        return 2;
    }
    run(display, *scene, packs); // all windows, GCs and fonts die before their display
    XCloseDisplay(display);
    return TEST_MAIN_RESULT();
}
