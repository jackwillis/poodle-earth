// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// The real X11 adapter over generated input (#256): presses, drags, pauses, exposes, overlay keys,
// Find choices, resizes and releases in random order, with refinement running in between. After
// every step:
//   - nothing is uploaded while a render is owed: the working frame still shows the old view;
//   - during a held drag only a moving frame changes the window (names included);
// and once everything has settled the native image is the final view, composed from a refinement
// that never saw the earlier ones. Two fixed cases cover what random input rarely lines up.
//
// The adapter is compiled in-process as in test_x11_approved_repaint; the private members are
// opened with a test-only `#define private public` and no production source is changed.
#include <X11/Xatom.h>

#define main x11_program_main
#define private public
// NOLINTNEXTLINE(bugprone-suspicious-include)
#include "../src/platform/x11/main.cpp"
#undef private
#undef main
#include "check.hpp"

// The harness reads `app.fb_` only after init() created it.
// NOLINTBEGIN(bugprone-unchecked-optional-access)
namespace {
using Pixels = std::vector<unsigned long>;
constexpr int kW = 200, kH = 150;

struct Rng {
    std::uint32_t state;
    unsigned below(unsigned n) {
        state = state * 1664525U + 1013904223U;
        return (state >> 8) % n;
    }
    double real(double low, double high) { return low + (high - low) * below(10000) / 10000.0; }
};

struct Driver {
    App app;
    const Scene& scene;
    ElevationPacks& packs;
    std::uint64_t now = monotonic_ns() / 1000000ULL + 1000; // ahead of the adapter's own clock
    Pixels approved; // the window as the last moving frame of this hold left it
    const char* step = "start";

    Driver(Display* display, const Scene& s, ElevationPacks& p, const Options& options)
        : app(display, s, p, options), scene(s), packs(p) {
        CHECK(app.init());
        drain();
        settle();
    }
    // Queued events (a resize or an expose) go through the adapter as its loop delivers them.
    void drain() {
        XSync(app.dpy_, False);
        while (XPending(app.dpy_) > 0) {
            XEvent ev{};
            XNextEvent(app.dpy_, &ev);
            guarded([&] { CHECK(!app.handle(ev)); });
        }
    }
    Pixels window() {
        XSync(app.dpy_, False);
        Pixels out;
        XImage* image = XGetImage(app.dpy_, app.win_, 0, 0, static_cast<unsigned>(kW),
                                  static_cast<unsigned>(kH), AllPlanes, ZPixmap);
        CHECK(image != nullptr);
        if (image == nullptr)
            return out;
        for (int y = 0; y < kH; ++y)
            for (int x = 0; x < kW; ++x)
                out.push_back(XGetPixel(image, x, y));
        XDestroyImage(image);
        return out;
    }
    void rule(bool ok, const char* what) {
        if (!ok)
            std::printf("after '%s': %s\n", step, what);
        CHECK(ok);
    }
    // Runs one piece of adapter work and checks what it put on the window.
    template <typename Work> void guarded(Work work) {
        const bool owed = app.need_redraw_;
        const auto uploads = app.t_.pack_ms.size();
        const bool held = presentation_held(app.model_);
        work();
        rule(app.t_.pack_ms.size() == uploads || !(owed || app.need_redraw_),
             "uploaded a frame while a render was owed");
        if (!held && presentation_held(app.model_))
            approved = window();
    }
    void send(const Msg& msg) {
        guarded([&] { app.apply(msg); });
    }
    void press(double x, double y) { send(PointerDown{now, x, y}); }
    void release() { // the event, not the message: the reader's path
        XEvent ev{};
        ev.xbutton.type = ButtonRelease;
        ev.xbutton.display = app.dpy_;
        ev.xbutton.window = app.win_;
        ev.xbutton.button = Button1;
        now = std::max<std::uint64_t>(now, monotonic_ns() / 1000000ULL);
        guarded([&] { app.handle(ev); });
    }
    void render() {
        if (!app.need_redraw_)
            return;
        app.present();
        app.need_redraw_ = false;
        if (presentation_held(app.model_))
            approved = window();
    }
    void check_hold() {
        if (presentation_held(app.model_) && !app.need_redraw_)
            rule(window() == approved, "the window changed during a hold");
    }
    void night() {
        guarded([&] { app.apply(SetShown{Shown::Night, !app.model_.view.night}); });
    }
    void expose() {
        XClearArea(app.dpy_, app.win_, 0, 0, 0, 0, True);
        drain();
    }
    void turn(unsigned steps) {
        send(Tick{now});
        render();
        for (; steps != 0 && app.runner_.active(); --steps)
            guarded([&] { app.refine_step(); });
    }
    void settle() {
        if (app.model_.dragging)
            release();
        for (int i = 0; i < 20; ++i) {
            now += 450; // past the settle delays and the double-click wait
            turn(1U << 20U);
        }
        rule(app.model_.stage == QualityStage::Refine && !app.model_.refine_active,
             "did not settle");
        rule(!app.upload_dirty_ && !app.need_redraw_, "settled with a frame still owed");
        if (test::failures() == 0)
            compare_with_fresh();
    }
    // The native image against the same view refined from nothing, with a separate runner,
    // overlays and the generic converter.
    void compare_with_fresh() {
        const auto& m = app.model_;
        Model model = m;
        model.has_settled = false;
        RefineRunner runner(scene);
        runner.set_places(app.place_scene_ ? &*app.place_scene_ : nullptr);
        auto fb = Framebuffer::create(m.camera.width, m.camera.height);
        CHECK(fb.has_value());
        start_refinement(model);
        CHECK(runner.start(model, &*fb, packs.for_model(model)));
        while (runner.active())
            runner.step(*fb, model, 1U << 20U);
        Overlays overlays;
        overlays.attach(&*app.countries_, &*app.country_scene_, &*app.places_, &*app.place_scene_);
        // Night follows the wall clock, so it is left out of the comparison: see run().
        ShownFrame shown;
        const auto& frame =
            shown.begin(overlays, *fb, m.camera, 0, true, -1.0, m.selection, m.view);
        const auto stride = static_cast<std::size_t>(app.image_->bytes_per_line);
        std::vector<std::uint8_t> want(stride * static_cast<std::size_t>(frame.height()));
        CHECK(convert_pixels_generic(frame, app.format_, want.data(), stride));
        shown.end();
        const auto row = pixel_row_bytes(app.format_, frame.width());
        bool same = true;
        for (int y = 0; y < frame.height(); ++y)
            same = same && std::memcmp(want.data() + static_cast<std::size_t>(y) * stride,
                                       app.image_->data + static_cast<std::size_t>(y) * stride,
                                       std::min(row, stride)) == 0;
        rule(app.model_.view.night || same, "the settled image is not the settled view");
    }
};

void generated(Display* display, const Scene& scene, ElevationPacks& packs, const Options& options,
               std::uint32_t seed) {
    Driver d(display, scene, packs, options);
    Rng rng{seed * 2654435761U + 1};
    for (unsigned n = 0; n != 60 && test::failures() == 0; ++n) {
        d.now += rng.below(4) == 0 ? rng.below(400) : rng.below(40);
        const auto x = rng.real(20, kW - 20), y = rng.real(20, kH - 20);
        switch (rng.below(12)) {
        case 0:
        case 1:
            d.step = "press or release";
            if (d.app.model_.dragging)
                d.release();
            else
                d.press(x, y);
            break;
        case 2:
        case 3:
            d.step = "move";
            d.send(PointerMove{d.now, x, y});
            break;
        case 4:
            d.step = "night";
            d.night();
            break;
        case 5:
            d.step = "expose";
            d.expose();
            break;
        case 6:
            d.step = "find";
            d.send(FindChosen{d.now,
                              {Selection::Kind::Country, rng.below(170)},
                              {rng.real(-80, 80), rng.real(-180, 180)}});
            break;
        case 7:
            d.step = "key";
            d.send(CommandIssued{d.now, static_cast<Command>(rng.below(9))});
            break;
        case 8:
            d.step = "names";
            d.guarded([&] {
                const auto& view = d.app.model_.view;
                if (d.app.opt_.drag_cities && rng.below(2) == 0)
                    d.app.apply(SetShown{Shown::CityNames, !view.city_names});
                else
                    d.app.apply(SetShown{Shown::CountryNames, !view.country_names});
            });
            break;
        case 9:
            d.step = "pause"; // long enough for a held drag to refine to the end
            for (int i = 0; i < 3; ++i) {
                d.now += 350;
                d.turn(1U << 20U);
            }
            break;
        default:
            d.step = "turn";
        }
        d.check_hold();
        d.turn(rng.below(30) * 20);
        d.check_hold();
    }
    d.step = "settle";
    if (d.app.model_.view.night)
        d.night();
    d.settle();
    if (test::failures() != 0)
        std::printf("seed %u\n", seed);
}

// A country chosen in Find changes the highlight and the view together. The working frame still
// shows the old view, so nothing may be shown until the new one is rendered.
void find_waits_for_its_view(Display* display, const Scene& scene, ElevationPacks& packs,
                             const Options& options) {
    Driver d(display, scene, packs, options);
    d.step = "find, settled";
    const auto before = d.window();
    d.send(FindChosen{d.now += 100, {Selection::Kind::Country, 60}, {-30, -60}});
    CHECK(d.app.need_redraw_);
    CHECK(d.window() == before);
    d.render();
    CHECK(d.window() != before);
    // Already centred: only the highlight changes, and it shows at once.
    d.settle();
    d.step = "find, already centred";
    const auto uploads = d.app.t_.pack_ms.size();
    d.send(FindChosen{d.now += 100, {Selection::Kind::Country, 3}, {-30, -60}});
    CHECK(!d.app.need_redraw_ && d.app.t_.pack_ms.size() == uploads + 1);
}

// A release publishes what the hold withheld whether it arrives as an event or as a recorded
// message (--script). Without the graticule the release owes no render that would hide the
// difference, and without names nothing else asks for one.
void release_publishes_by_either_path(Display* display, const Scene& scene, ElevationPacks& packs,
                                      const Options& options) {
    for (const bool event : {true, false}) {
        Driver d(display, scene, packs, options);
        d.step = event ? "release event" : "release message";
        d.app.model_.view.country_names = d.app.model_.view.city_names = false;
        d.send(CommandIssued{d.now += 100, Command::ToggleGraticule});
        d.settle();
        d.press(100, 75);
        d.send(PointerMove{d.now += 10, 130, 80});
        d.render();
        d.night();
        CHECK(d.app.upload_dirty_ && !d.app.need_redraw_);
        const auto uploads = d.app.t_.pack_ms.size();
        if (event)
            d.release();
        else
            d.send(PointerUp{d.now += 10});
        CHECK(d.app.t_.pack_ms.size() == uploads + 1 && !d.app.upload_dirty_);
    }
}

// A resize message carries no time. The adapter gives the settle clock its start at once, not
// when the settle delay's wake comes.
void resize_starts_the_clock(Display* display, const Scene& scene, ElevationPacks& packs,
                             const Options& options) {
    Driver d(display, scene, packs, options);
    CHECK(d.app.make_buffers(kW - 40, kH - 20));
    d.app.apply(Resize{kW - 40, kH - 20});
    CHECK(d.app.need_redraw_ && !d.app.model_.stage_needs_time && d.app.wake_at_ms_ != 0);
}

// --drag-cities (#346 experiment): every frame of a held drag carries the dots and city names of
// its own camera; the names chosen last move with the globe between choices and stay through the
// release; and the settled window is the one the program shows without the switch.
void drag_keeps_cities(Display* display, const Scene& scene, ElevationPacks& packs,
                       Options options) {
    for (const int zoom_steps : {0, 5}) { // the whole globe, then a regional view
        std::array<Pixels, 2> settled;
        std::array<std::size_t, 2> dotted{};
        for (const bool on : {false, true}) {
            options.drag_cities = on;
            Driver d(display, scene, packs, options);
            d.step = on ? "drag with cities" : "drag without cities";
            for (int i = 0; i < zoom_steps; ++i)
                d.send(CommandIssued{d.now += 100, Command::ZoomIn});
            d.settle();
            d.press(100, 75);
            std::size_t cities_up = 0;
            for (int n = 1; n <= 9; ++n) {
                d.send(PointerMove{d.now += 10, 100.0 + 4 * n, 75.0 + n});
                d.render();
                const auto& m = d.app.model_;
                CHECK(presentation_held(m));
                const auto& p = d.app.placement_;
                CHECK(p.key && p.key->generation == m.generation && p.key->cities == on);
                const auto cities = p.large_cities + p.small_cities;
                CHECK(on || cities == 0);
                cities_up += cities;
                // The working frame is a fresh moving render at this camera, with this camera's
                // dots on it or without any.
                auto want = Framebuffer::create(m.camera.width, m.camera.height);
                CHECK(want.has_value());
                RefineRunner fresh(scene);
                fresh.render_moving(*want, m, packs.for_model(m));
                const auto same = [&] {
                    bool equal = true;
                    for (int y = 0; y < want->height(); ++y)
                        for (int x = 0; x < want->width(); ++x)
                            equal = equal && want->pixel(x, y) == d.app.fb_->pixel(x, y);
                    return equal;
                };
                if (on) {
                    dotted[1] += same() ? 0 : 1;
                    d.app.place_scene_->draw(*want, m.camera);
                }
                CHECK(same());
            }
            CHECK((cities_up != 0) == on);
            CHECK(d.app.drag_label_reattaches_ == 6); // chosen on frames 1, 5 and 9
            const auto last = d.app.placement_;
            const auto placements = d.app.label_placements_;
            d.release();
            CHECK(d.app.keeping_released_names());
            CHECK(d.app.label_placements_ == placements);
            CHECK(d.app.placement_.large_cities == last.large_cities &&
                  d.app.placement_.small_cities == last.small_cities);
            d.settle();
            settled[on ? 1 : 0] = d.window();
        }
        CHECK(settled[0] == settled[1]);
        CHECK(dotted[1] == 9);
    }
}
} // namespace
// NOLINTEND(bugprone-unchecked-optional-access)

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
    options.width = kW;
    options.height = kH;
    find_waits_for_its_view(display, *scene, packs, options);
    release_publishes_by_either_path(display, *scene, packs, options);
    resize_starts_the_clock(display, *scene, packs, options);
    for (std::uint32_t seed = 0; seed != 40 && test::failures() == 0; ++seed)
        generated(display, *scene, packs, options, seed);
    drag_keeps_cities(display, *scene, packs, options);
    options.drag_cities = true;
    for (std::uint32_t seed = 0; seed != 8 && test::failures() == 0; ++seed)
        generated(display, *scene, packs, options, seed);
    XCloseDisplay(display);
    return TEST_MAIN_RESULT();
}
