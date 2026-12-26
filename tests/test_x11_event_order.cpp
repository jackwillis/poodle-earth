// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// Pointer events that queue up while the program is busy mean the same as events handled one at a
// time. The other X11 tests drain the queue after every event, so they cannot see an event being
// taken out of order. The adapter is compiled in-process as in test_x11_find.
#define main x11_program_main
#define private public
// NOLINTNEXTLINE(bugprone-suspicious-include)
#include "../src/platform/x11/main.cpp"
#undef private
#undef main
#include "check.hpp"

namespace {

struct Step {
    int type; // ButtonPress, ButtonRelease or MotionNotify
    int x, y;
    unsigned state; // the buttons held before the event, as the server reports them
};
void send(App& app, const Step& step) {
    XEvent e{};
    e.type = step.type;
    e.xany.display = app.dpy_;
    e.xany.window = app.win_;
    long mask = PointerMotionMask;
    if (step.type == MotionNotify) {
        e.xmotion.x = step.x;
        e.xmotion.y = step.y;
        e.xmotion.state = step.state;
    } else {
        e.xbutton.button = Button1;
        e.xbutton.x = step.x;
        e.xbutton.y = step.y;
        e.xbutton.state = step.state;
        mask = step.type == ButtonPress ? ButtonPressMask : ButtonReleaseMask;
    }
    XSendEvent(app.dpy_, app.win_, False, mask, &e);
}
void drain(App& app) {
    XSync(app.dpy_, False);
    while (XPending(app.dpy_) > 0) {
        XEvent ev{};
        XNextEvent(app.dpy_, &ev);
        CHECK(!app.handle(ev));
    }
}
struct Outcome {
    LatLon center;
    bool click_waiting;
    bool dragging;
};
Outcome play(Display* dpy, const Scene& scene, ElevationPacks& packs, std::span<const Step> steps,
             bool queued) {
    Options opt;
    opt.width = 320;
    opt.height = 240;
    App app(dpy, scene, packs, opt);
    CHECK(app.init());
    drain(app);
    for (const Step& step : steps) {
        send(app, step);
        if (!queued)
            drain(app);
    }
    drain(app);
    return {center_of(app.model_.camera), app.model_.pick_pending, app.model_.dragging};
}

} // namespace

int main() {
    Display* dpy = XOpenDisplay(nullptr);
    if (dpy == nullptr) {
        std::fprintf(stderr, "no display\n");
        return 1;
    }
    const auto atlas = Atlas::parse(kEmbeddedAtlasData, kEmbeddedAtlasSize);
    CHECK(atlas.has_value());
    const auto scene = atlas ? Scene::create(*atlas) : std::nullopt;
    CHECK(scene.has_value());
    ElevationPacks packs;
    CHECK(packs.initialize(kEmbeddedElevationData, kEmbeddedElevationSize));
    if (!scene)
        return 1;
    constexpr unsigned held = Button1Mask;
    const std::vector<Step> drag = {{ButtonPress, 160, 120, 0},
                                    {MotionNotify, 180, 120, held},
                                    {MotionNotify, 200, 120, held},
                                    {ButtonRelease, 200, 120, held}};
    std::vector<Step> drag_then_hover = drag; // the pointer goes on after the button is up
    drag_then_hover.push_back({MotionNotify, 230, 125, 0});
    std::vector<Step> hover_then_drag = {{MotionNotify, 150, 118, 0}};
    hover_then_drag.insert(hover_then_drag.end(), drag.begin(), drag.end());
    const std::vector<Step> click_then_hover = {
        {ButtonPress, 160, 120, 0}, {ButtonRelease, 160, 120, held}, {MotionNotify, 200, 130, 0}};
    const std::array<const std::vector<Step>*, 3> drags = {&drag, &drag_then_hover,
                                                           &hover_then_drag};
    for (const auto* steps : drags) {
        const Outcome one = play(dpy, *scene, packs, *steps, false);
        const Outcome all = play(dpy, *scene, packs, *steps, true);
        CHECK(one.center.lon_deg < -10.0); // dragging right turns the globe west, from longitude 0
        CHECK(!one.click_waiting && !one.dragging);
        CHECK_NEAR(all.center.lon_deg, one.center.lon_deg, 1e-9);
        CHECK_NEAR(all.center.lat_deg, one.center.lat_deg, 1e-9);
        CHECK(!all.click_waiting && !all.dragging); // it was a drag, not a click
    }
    const Outcome click = play(dpy, *scene, packs, click_then_hover, true);
    CHECK_NEAR(click.center.lon_deg, 0.0, 1e-9);
    CHECK(click.click_waiting && !click.dragging);
    XCloseDisplay(dpy);
    std::printf("x11 event order: %d failures\n", test::failures());
    return test::failures() ? 1 : 0;
}
