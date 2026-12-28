// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// A change that redraws the view already on screen (the graticule, the borders or the look) keeps
// the names and the city dots up while the terrain refines again (#256). A change of view does not.
// Names are found in the window's own pixels, read back from the server; dots in the native image.
//
// The adapter is compiled in-process, as in test_x11_approved_repaint, with its private members
// opened by a test-only define after every standard and X11 header.
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/cursorfont.h>
#include <X11/keysym.h>
#include <malloc.h>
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
#include <string>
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
struct SameView {
    App& app;
    std::uint64_t time = 1000000;
    std::size_t fewest_names = 0, fewest_dots = 0, frames = 0;

    // Names with some pixel of their own on the window: one that differs from the image under it.
    std::size_t names() const {
        XSync(app.dpy_, False);
        const int w = app.model_.camera.width, h = app.model_.camera.height;
        XImage* window = XGetImage(app.dpy_, app.win_, 0, 0, static_cast<unsigned>(w),
                                   static_cast<unsigned>(h), AllPlanes, ZPixmap);
        CHECK(window != nullptr);
        if (window == nullptr)
            return 0;
        const auto mask = app.format_.red_mask | app.format_.green_mask | app.format_.blue_mask;
        const auto& p = app.placement_;
        const auto total = p.countries + p.large_cities + p.small_cities;
        std::size_t found = 0;
        for (std::size_t i = 0; i < total; ++i) {
            const auto& box = app.placed_labels_[i].box;
            bool seen = false;
            for (int y = std::max(0, box.top); y < std::min(h, box.bottom) && !seen; ++y)
                for (int x = std::max(0, box.left); x < std::min(w, box.right) && !seen; ++x)
                    seen = ((XGetPixel(window, x, y) ^ XGetPixel(app.image_, x, y)) & mask) != 0;
            found += seen ? 1 : 0;
        }
        XDestroyImage(window);
        return found;
    }
    // Cities on the near side, well inside the disc, whose dot's white middle is in the image.
    std::size_t dots() const {
        const auto mask = app.format_.red_mask | app.format_.green_mask | app.format_.blue_mask;
        std::size_t found = 0;
        for (const auto& city : app.place_labels_) {
            const auto v = to_camera_space(app.model_.camera, city.anchor);
            const auto at = to_screen(app.model_.camera, v);
            if (v.z > 0.3 && at.x > 1 && at.y > 1 && at.x < app.model_.camera.width - 1 &&
                at.y < app.model_.camera.height - 1)
                found += (XGetPixel(app.image_, static_cast<int>(at.x), static_cast<int>(at.y)) &
                          mask) == mask
                             ? 1
                             : 0;
        }
        return found;
    }
    void look() {
        fewest_names = std::min(fewest_names, names());
        fewest_dots = std::min(fewest_dots, dots());
        ++frames;
    }
    void render(bool watch) {
        if (!app.need_redraw_)
            return;
        app.present();
        app.need_redraw_ = false;
        if (watch)
            look();
    }
    // Runs the adapter's own steps until the view has settled, looking at the window on the way.
    void settle(bool watch) {
        render(watch);
        for (int i = 0; i < 1000000; ++i) {
            if (app.runner_.active()) {
                const auto shown = app.t_.present_ms.size();
                app.refine_step();
                if (watch && app.t_.present_ms.size() != shown)
                    look();
            } else if (app.model_.stage == QualityStage::Refine && !app.model_.refine_active) {
                return;
            } else {
                time += 50;
                app.apply(Tick{time});
            }
            render(watch);
        }
        CHECK(false); // never settled
    }
    void change(const Msg& msg) {
        fewest_names = names();
        fewest_dots = dots();
        frames = 0;
        app.apply(msg);
        settle(true);
        CHECK(frames > 1);
    }
    CommandIssued command(Command c) { return {time += 5000, c}; }
};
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
    options.width = 480;
    options.height = 360;
    {
        App app(display, *scene, packs, options);
        CHECK(app.init());
        XMoveWindow(display, app.win_, 0, 0);
        if (app.toolbar_ != 0)
            XMoveWindow(display, app.toolbar_, 0, 420);
        SameView view{app};
        // The first Expose arrives while a frame is owed, so it only marks the window ready.
        app.need_redraw_ = true;
        XSync(display, False);
        while (XPending(display) > 0) {
            XEvent event{};
            XNextEvent(display, &event);
            CHECK(!app.handle(event));
        }
        view.settle(false);
        const auto names = view.names(), dots = view.dots();
        const auto all =
            app.placement_.countries + app.placement_.large_cities + app.placement_.small_cities;
        CHECK(names == all && names > 10 && dots > 10);
        CHECK(app.placement_.large_cities > 0);

        for (const Command command :
             {Command::ToggleGraticule, Command::ToggleGraticule, Command::ToggleBorders,
              Command::ToggleBorders, Command::CycleStyle, Command::CycleStyle}) {
            view.change(view.command(command));
            CHECK(view.fewest_names == names);
            CHECK(view.fewest_dots >= dots); // a label or a line may hide or fake none here
        }
        // Two changes before the first has settled.
        view.fewest_names = names;
        app.apply(view.command(Command::ToggleBorders));
        view.render(true);
        app.apply(view.command(Command::ToggleBorders));
        view.settle(true);
        CHECK(view.fewest_names == names);

        // Names the reader turns off meanwhile go at once, and the others come back with the view.
        app.apply(view.command(Command::ToggleBorders));
        view.render(false);
        CHECK(app.labels_shown_);
        app.city_names_ = false;
        app.reshow();
        CHECK(!app.labels_shown_ || app.placement_.large_cities + app.placement_.small_cities == 0);
        view.settle(false);
        CHECK(app.placement_.countries > 0 && app.placement_.large_cities == 0);
        app.city_names_ = true;
        app.reshow();

        // Another view: its first frame keeps neither the old names nor the old dots.
        app.apply(view.command(Command::Left));
        view.render(false);
        CHECK(!app.labels_shown_);
        CHECK(view.dots() < dots / 2);
        view.settle(false);
        app.apply(Wheel{view.time += 5000, 1});
        view.render(false);
        CHECK(!app.labels_shown_);
        view.settle(false);
        // A drag that starts now shows no city names and no dots.
        app.apply(PointerDown{view.time += 5000, 240, 180});
        app.apply(PointerMove{view.time + 10, 244, 180});
        view.render(false);
        CHECK(presentation_held(app.model_));
        CHECK(app.placement_.large_cities + app.placement_.small_cities == 0);
        CHECK(view.dots() < dots / 2);
    }
    XCloseDisplay(display);
    return TEST_MAIN_RESULT();
}
