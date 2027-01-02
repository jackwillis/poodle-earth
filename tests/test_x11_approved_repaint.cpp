// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// Regression: during a held drag an Expose repaints the last approved native image, never the live
// framebuffer, and leaves the refinement job alone. Drives the real X11 adapter's event handler
// with a server-generated Expose (the window is cleared first, so only a repaint can restore
// pixels) and reads the window back. The L arm (explicit live upload) is the negative control: if
// it cannot be told from the approved image the test fails as inconclusive rather than passing.
//
// The adapter is compiled in-process (like test_x11_resize) so its real event handler runs. The
// private members are opened with a test-only `#define private public` after every standard and X11
// header is already included; no production source or header is changed.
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

enum class Arm : std::uint8_t { Idle, P, L };
enum class Variant : std::uint8_t { Min, Mid, Tail };

const char* arm_name(Arm a) {
    switch (a) {
    case Arm::Idle:
        return "N";
    case Arm::P:
        return "P";
    case Arm::L:
        return "L";
    }
    return "?";
}
const char* variant_name(Variant v) {
    switch (v) {
    case Variant::Min:
        return "min";
    case Variant::Mid:
        return "mid";
    case Variant::Tail:
        return "tail";
    }
    return "?";
}

constexpr int kW = 200, kH = 150;          // globe pane; the sidebar is a child window to its right
using Pixels = std::vector<std::uint32_t>; // masked pixel values of the globe pane, row-major

std::uint64_t fnv(const void* data, std::size_t size, std::uint64_t h = 1469598103934665603ULL) {
    const auto* p = static_cast<const std::uint8_t*>(data);
    for (std::size_t i = 0; i < size; ++i)
        h = (h ^ p[i]) * 1099511628211ULL;
    return h;
}
std::size_t diff_count(const Pixels& a, const Pixels& b) {
    if (a.size() != b.size())
        return a.size() + b.size();
    std::size_t n = 0;
    for (std::size_t i = 0; i < a.size(); ++i)
        n += a[i] != b[i];
    return n;
}

// The harness reads `app.fb_` only after init() created it; a missing frame would abort the run.
// NOLINTBEGIN(bugprone-unchecked-optional-access)
struct AfTest {
    // The pixel format's value mask over the three channels, as verify_window uses.
    static unsigned long mask(const App& app) {
        return app.format_.red_mask | app.format_.green_mask | app.format_.blue_mask;
    }
    static unsigned long value_at(const App& app, const std::uint8_t* base, std::size_t stride,
                                  int x, int y) {
        const int bytes = app.format_.bits_per_pixel / 8;
        const std::uint8_t* p = base + static_cast<std::size_t>(y) * stride +
                                static_cast<std::size_t>(x) * static_cast<std::size_t>(bytes);
        unsigned long v = 0;
        for (int k = 0; k < bytes; ++k) {
            const int shift = 8 * (app.format_.msb_first ? bytes - 1 - k : k);
            v |= static_cast<unsigned long>(p[k]) << shift;
        }
        return v & mask(app);
    }
    // What the window really holds (server readback), the globe pane only.
    static Pixels window(App& app) {
        XSync(app.dpy_, False);
        Pixels out(static_cast<std::size_t>(kW) * kH, 0);
        XImage* img = XGetImage(app.dpy_, app.win_, 0, 0, kW, kH, AllPlanes, ZPixmap);
        CHECK(img != nullptr);
        if (img == nullptr)
            return out;
        const unsigned long m = mask(app);
        for (int y = 0; y < kH; ++y)
            for (int x = 0; x < kW; ++x)
                out[static_cast<std::size_t>(y) * kW + x] =
                    static_cast<std::uint32_t>(XGetPixel(img, x, y) & m);
        XDestroyImage(img);
        return out;
    }
    // The adapter's own native image (what resend() would send).
    // The toolbar's Country Names box, read back from the server.
    static Pixels toolbar_names_box(App& app) {
        XSync(app.dpy_, False);
        constexpr int kBoxW = 123, kBoxH = 23;
        Pixels out(static_cast<std::size_t>(kBoxW) * kBoxH, 0);
        XImage* img =
            XGetImage(app.dpy_, app.toolbar_, 8, kToolbarHeight, kBoxW, kBoxH, AllPlanes, ZPixmap);
        CHECK(img != nullptr);
        if (img == nullptr)
            return out;
        const unsigned long m = mask(app);
        for (int y = 0; y < kBoxH; ++y)
            for (int x = 0; x < kBoxW; ++x)
                out[static_cast<std::size_t>(y) * kBoxW + x] =
                    static_cast<std::uint32_t>(XGetPixel(img, x, y) & m);
        XDestroyImage(img);
        return out;
    }
    static Pixels native(const App& app) {
        Pixels out(static_cast<std::size_t>(kW) * kH, 0);
        const auto* base = reinterpret_cast<const std::uint8_t*>(app.image_->data);
        const auto stride = static_cast<std::size_t>(app.image_->bytes_per_line);
        for (int y = 0; y < kH; ++y)
            for (int x = 0; x < kW; ++x)
                out[static_cast<std::size_t>(y) * kW + x] =
                    static_cast<std::uint32_t>(value_at(app, base, stride, x, y));
        return out;
    }
    // Independent conversion (generic converter) of the live frame. `composed` runs it through a
    // private ShownFrame exactly as upload() would (overlays, scale, compass, progress bar).
    static Pixels live(App& app, bool composed) {
        const std::size_t stride = pixel_row_bytes(app.format_, kW);
        std::vector<std::uint8_t> bytes(stride * kH);
        if (composed) {
            ShownFrame probe;
            probe.set_scale_units(app.model_.prefs.units);
            const bool settled = frame_settled(app.model_, app.runner_.active());
            const Framebuffer& shown = probe.begin(
                app.overlays_, *app.fb_, app.model_.camera,
                static_cast<std::int64_t>(std::time(nullptr)), settled,
                bar_progress(app.model_, app.runner_.job()), app.model_.selection, app.model_.view);
            CHECK(convert_pixels_generic(shown, app.format_, bytes.data(), stride));
            probe.end();
        } else {
            CHECK(convert_pixels_generic(*app.fb_, app.format_, bytes.data(), stride));
        }
        Pixels out(static_cast<std::size_t>(kW) * kH, 0);
        for (int y = 0; y < kH; ++y)
            for (int x = 0; x < kW; ++x)
                out[static_cast<std::size_t>(y) * kW + x] =
                    static_cast<std::uint32_t>(value_at(app, bytes.data(), stride, x, y));
        return out;
    }
    static std::uint64_t fb_hash(const App& app) {
        return fnv(app.fb_->data(), app.fb_->byte_size());
    }
    static bool all_background(const Pixels& p, std::uint32_t background) {
        return std::all_of(p.begin(), p.end(), [&](std::uint32_t v) { return v == background; });
    }

    struct Counts {
        std::size_t uploads = 0, presents = 0, exposes = 0;
    };
    static Counts counts(const App& app) {
        return {app.t_.pack_ms.size(), app.t_.present_ms.size(), 0};
    }

    // Drain the real X event queue. A count==0 Expose on the globe window is dispatched per arm.
    static Counts drain(App& app, Arm arm) {
        const auto before = counts(app);
        std::size_t exposes = 0;
        XSync(app.dpy_, False);
        while (XPending(app.dpy_) > 0) {
            XEvent ev{};
            XNextEvent(app.dpy_, &ev);
            if (ev.type == Expose && ev.xany.window == app.win_ && ev.xexpose.count == 0) {
                ++exposes;
                app.first_expose_ = true;
                if (arm == Arm::L) { // deliberate live conversion
                    if (app.fb_) // unguarded: the control must show live pixels whatever the state
                        app.upload(0, app.fb_->height());
                    continue;
                }
            }
            CHECK(!app.handle(ev));
        }
        const auto after = counts(app);
        return {after.uploads - before.uploads, after.presents - before.presents, exposes};
    }
    static void render(App& app) {
        if (app.need_redraw_) {
            app.present();
            app.need_redraw_ = false;
        }
    }
    static std::uint32_t background(App& app) {
        return static_cast<std::uint32_t>(BlackPixel(app.dpy_, DefaultScreen(app.dpy_)) &
                                          mask(app));
    }
    // A real Expose: the server clears the window (to the background pixel) and queues the event.
    static void clear_window(App& app) {
        XClearArea(app.dpy_, app.win_, 0, 0, 0, 0, True);
        XSync(app.dpy_, False);
    }
    static std::uint64_t now_ms() { return monotonic_ns() / 1000000ULL; }

    static void release(App& app, Arm arm) {
        XEvent ev{};
        ev.xbutton.type = ButtonRelease;
        ev.xbutton.display = app.dpy_;
        ev.xbutton.window = app.win_;
        ev.xbutton.button = Button1;
        ev.xbutton.x = kW / 2 + 20;
        ev.xbutton.y = kH / 2 + 10;
        XSendEvent(app.dpy_, app.win_, False, ButtonReleaseMask, &ev);
        drain(app, arm);
        render(app); // the event loop presents a pending redraw after the events
    }

    static void start_scene(App& app) {
        CHECK(app.init());
        app.model_.view.country_names = false; // The expected frame excludes native label overlays.
        app.model_.view.city_names = false;
        XMoveWindow(app.dpy_, app.win_, 0, 0);
        XMoveWindow(app.dpy_, app.toolbar_, 0, 400);
        drain(app, Arm::P); // map/configure/initial Expose; ignored while need_redraw_ is set
    }

    // The sequence reaches a held, refining state with an approved moving frame on screen.
    struct Held {
        Pixels r0, n0, live0;
        std::uint64_t f0 = 0;
        std::size_t publications = 0, steps = 0, d_native = 0, d_raw = 0;
    };

    static void line(const char* key, const std::string& value) {
        std::printf("OBS %s=%s\n", key, value.c_str());
    }
    static std::string h(std::uint64_t v) {
        char b[24];
        std::snprintf(b, sizeof b, "%016llx", static_cast<unsigned long long>(v));
        return b;
    }
    static std::string n(std::size_t v) { return std::to_string(v); }

    static constexpr std::uint64_t kDragMoveMs = 100010;
    static void start_drag(App& app) {
        render(app); // the initial frame; becomes approved
        app.apply(Tick{kDragMoveMs - 10});
        // A drag past the slop: the moving frame is presented while held.
        app.apply(PointerDown{kDragMoveMs - 9, 100.0, 75.0});
        app.apply(PointerMove{kDragMoveMs, 120.0, 85.0});
        CHECK(presentation_held(app.model_));
        render(app);
        CHECK(app.frame_valid_ && !app.need_redraw_);
    }

    static bool enter_hold(App& app, Variant variant, Held& s, const std::string& tag) {
        start_drag(app);
        s.r0 = window(app);
        s.n0 = native(app);
        s.f0 = fb_hash(app);
        if (!app.model_.view.country_names)
            CHECK(diff_count(s.r0, s.n0) == 0); // a full upload without native glyphs
        // The drag pauses: refinement starts but is not presented.
        app.apply(Tick{kDragMoveMs + kDragPauseMs});
        app.apply(Tick{kDragMoveMs + kDragPauseMs + kRefineDelayMs});
        CHECK(app.runner_.active() && presentation_held(app.model_));
        if (!app.runner_.active())
            return false;
        const auto bands0 = app.refine_bands_;
        const auto uploads0 = app.t_.pack_ms.size();
        const std::size_t threshold =
            std::max<std::size_t>(64, static_cast<std::size_t>(kW) * kH / 200);
        std::size_t guard = 0;
        for (;;) {
            app.refine_step();
            ++s.steps;
            if (variant == Variant::Tail) {
                if (!app.runner_.active())
                    break;
            } else if (variant == Variant::Min || app.refine_bands_ - bands0 >= 6) {
                // `min`: the first step at which live and approved differ at all. `mid`: a
                // substantial, still-running refinement. Composing the live frame is slow, so
                // `mid` waits for its six bands before it compares.
                s.live0 = live(app, true);
                s.d_native = diff_count(s.live0, s.n0);
                if (variant == Variant::Min && s.d_native > 0)
                    break;
                if (variant == Variant::Mid && s.d_native >= threshold)
                    break;
            }
            if (++guard > 2000000 || !app.runner_.active())
                break;
        }
        s.publications = app.refine_bands_ - bands0;
        s.live0 = live(app, true);
        s.d_native = diff_count(s.live0, s.n0);
        s.d_raw = diff_count(live(app, false), s.n0);
        CHECK(app.t_.pack_ms.size() == uploads0); // held: refinement uploaded nothing
        line((tag + ".publications").c_str(), n(s.publications));
        line((tag + ".steps").c_str(), n(s.steps));
        return true;
    }

    static std::string tag_of(int depth, const char* what, Arm arm) {
        return std::string("d") + std::to_string(depth) + "." + what + "." + arm_name(arm);
    }

    // One held-drag scenario. `verify` runs the adapter with --verify-pixels semantics.
    static void run(Display* display, const Scene& scene, ElevationPacks& packs, Arm arm,
                    Variant variant, int depth, bool verify = false) {
        const std::string tag = tag_of(
            depth, (std::string(variant_name(variant)) + (verify ? "+verify" : "")).c_str(), arm);
        Options options;
        options.width = kW;
        options.height = kH;
        options.verify_pixels = verify;
        App app(display, scene, packs, options);
        start_scene(app);
        Held s;
        const bool held = enter_hold(app, variant, s, tag);
        CHECK(held);
        if (!held)
            return;
        const std::size_t threshold =
            std::max<std::size_t>(64, static_cast<std::size_t>(kW) * kH / 200);
        // Validity: the approved and the live (composed) presentation demonstrably differ.
        CHECK(variant == Variant::Min ? s.d_native > 0 : s.d_native >= threshold);
        CHECK(app.runner_.active() == (variant != Variant::Tail));
        const auto* job = app.runner_.job();
        const auto generation = app.model_.generation;
        const double progress = job != nullptr ? job->progress() : -1.0;
        const auto f_before = fb_hash(app);
        const auto frames_before = app.verified_frames_;

        if (arm != Arm::Idle) {
            clear_window(app);
            CHECK(all_background(window(app), background(app))); // only a repaint can restore it
            const auto c = drain(app, arm); // the real Expose queued by the server
            CHECK(c.exposes == 1);
            const Pixels r1 = window(app);
            const Pixels n1 = native(app);
            line((tag + ".uploads_during_expose").c_str(), n(c.uploads));
            line((tag + ".resends_during_expose").c_str(), n(c.presents - c.uploads));
            line((tag + ".D_R1_vs_R0").c_str(), n(diff_count(r1, s.r0)));
            line((tag + ".D_R1_vs_liveComposed").c_str(), n(diff_count(r1, s.live0)));
            CHECK(fb_hash(app) == f_before); // no repaint touches the live frame
            if (arm == Arm::P) {
                // The contract: the approved image is shown again, unconverted and intact.
                CHECK(c.uploads == 0 && c.presents - c.uploads == 1);
                CHECK(diff_count(r1, s.r0) == 0);
                CHECK(diff_count(n1, s.n0) == 0);
                CHECK(diff_count(r1, s.live0) > 0);
            } else { // negative control: a live conversion must be distinguishable from approved
                CHECK(diff_count(r1, s.live0) == 0 && diff_count(r1, s.r0) > 0);
            }
        }
        // The job, generation and progress are untouched and the refinement completes.
        CHECK(app.model_.generation == generation);
        CHECK(app.runner_.job() == job);
        CHECK(app.runner_.active() == (variant != Variant::Tail));
        if (job != nullptr) // no refinement step ran since `progress` was read, so exact equality
            CHECK(app.runner_.job()->progress() == progress);
        std::size_t more = 0;
        while (app.runner_.active() && more < 4000000) {
            app.refine_step();
            ++more;
        }
        CHECK(!app.runner_.active() && !app.model_.refine_active);
        CHECK(app.model_.generation == generation);
        CHECK(presentation_held(app.model_));
        const Pixels held_end = window(app);
        // Held: neither the repaint nor the completion may show the finished result early.
        if (arm == Arm::P || arm == Arm::Idle)
            CHECK(diff_count(held_end, s.r0) == 0);

        const auto before_release = counts(app);
        release(app, arm);
        const auto after_release = counts(app);
        const Pixels rel = window(app);
        const Pixels expected = live(app, true); // the settled composed presentation
        line((tag + ".uploads_on_release").c_str(),
             n(after_release.uploads - before_release.uploads));
        line((tag + ".D_Rrelease_vs_settled").c_str(), n(diff_count(rel, expected)));
        if (arm == Arm::P || arm == Arm::Idle) {
            CHECK(after_release.uploads - before_release.uploads == 1);
            CHECK(diff_count(rel, expected) == 0);
            CHECK(diff_count(rel, s.r0) > 0); // the finished result replaced the approved frame
        }
        if (verify) {
            CHECK(app.pixels_ok_);
            CHECK(app.verified_frames_ > frames_before);
            line((tag + ".pixels_ok").c_str(), app.pixels_ok_ ? "1" : "0");
        }
    }

    static void release_with_names(Display* display, const Scene& scene, ElevationPacks& packs,
                                   int depth, bool graticule, std::optional<Variant> paused) {
        const std::string tag = std::string("d") + std::to_string(depth) + ".names-release." +
                                (paused ? variant_name(*paused) : "moving") +
                                (graticule ? ".grid" : ".no-grid");
        Options options;
        options.width = kW;
        options.height = kH;
        App app(display, scene, packs, options);
        start_scene(app);
        app.model_.view.country_names = true;
        app.model_.view.city_names = true;
        if (!graticule)
            app.apply(CommandIssued{0, Command::ToggleGraticule});
        CHECK(app.model_.layers.graticule == graticule);
        Held held;
        if (paused) {
            if (!enter_hold(app, *paused, held, tag))
                return;
            CHECK(held.f0 != fb_hash(app)); // terrain changed while presentation was held
            CHECK(diff_count(window(app), held.r0) == 0);
        } else {
            start_drag(app);
        }
        CHECK(diff_count(window(app), native(app)) > 0); // native country glyphs are on screen
        const auto held_key = app.placement_.key;
        CHECK(held_key && held_key->countries && !held_key->cities);

        const auto terrain_before = fb_hash(app);
        const auto renders_before = app.t_.render_ms.size();
        const auto camera = app.model_.camera;
        const auto generation = app.model_.generation;
        const auto* job = app.runner_.job();
        const bool refining = app.runner_.active();
        release(app, Arm::P);
        const auto renders = app.t_.render_ms.size() - renders_before;
        const bool terrain_preserved = fb_hash(app) == terrain_before;
        line((tag + ".renders").c_str(), n(renders));
        line((tag + ".terrain_preserved").c_str(), terrain_preserved ? "1" : "0");
        CHECK(!presentation_held(app.model_));
        CHECK(same_orientation(app.model_.camera, camera));
        CHECK(app.model_.camera.radius_px == camera.radius_px);
        CHECK(app.model_.generation == (paused ? generation : generation + 1));
        CHECK(app.runner_.active() == refining && app.runner_.job() == job);
        if (paused || !graticule) {
            CHECK(renders == 0);
            CHECK(terrain_preserved);
        } else {
            CHECK(renders == 1); // the model restores the graticule on an ordinary release
            CHECK(!terrain_preserved);
        }

        CHECK(diff_count(native(app), live(app, true)) == 0); // published live terrain
        const auto released = window(app);
        const auto label_pixels = diff_count(released, native(app));
        if (paused) {
            const auto key = app.placement_.key;
            CHECK(key && key->countries && key->cities);
            CHECK(app.placement_.large_cities + app.placement_.small_cities > 0);
            CHECK(label_pixels > 0); // post-release labels on the existing terrain
            app.model_.view.city_names = false;
            app.reshow();
            CHECK(diff_count(released, window(app)) > 0); // the upgraded set drew city glyphs
        } else {
            // #396: the drag's country names stay on the released view, as placed, until its own
            // labels are ready. (This replaced `label_pixels == 0`: the release used to wipe them
            // for the settle delay plus the first band, which showed as a flash.)
            CHECK(label_pixels > 0);
            CHECK(app.placement_.key == held_key); // drawn as placed, not placed again
            CHECK(app.keeping_released_names());
            const auto drag_placed = app.placement_.countries;
            // Wait out the settle delay: the names are still up, and nothing refines yet.
            std::uint64_t at = now_ms() + kSettleDelayMs + 5;
            app.apply(Tick{at});
            render(app);
            CHECK(app.model_.stage == QualityStage::Settle);
            CHECK(diff_count(window(app), native(app)) > 0);
            CHECK(app.placement_.key == held_key && app.placement_.countries == drag_placed);
            // The first refined presentation: the released view's labels replace the kept ones.
            for (int i = 0; i < 8 && !app.runner_.active(); ++i) {
                at += kRefineDelayMs + 1;
                app.apply(Tick{at});
            }
            CHECK(app.runner_.active() && labels_ready(app.model_));
            CHECK(!app.keeping_released_names());
            const auto uploads = app.t_.pack_ms.size();
            for (int i = 0; i < 10000 && app.runner_.active() && app.t_.pack_ms.size() == uploads;
                 ++i)
                app.refine_step();
            CHECK(app.t_.pack_ms.size() > uploads); // the first refined band was presented
            const auto key = app.placement_.key;
            CHECK(key && key->countries && key->cities && key->generation == app.model_.generation);
            CHECK(diff_count(window(app), native(app)) > 0); // names on the refined frame
            line((tag + ".kept_countries").c_str(), n(drag_placed));
        }
    }

    // #396 cancellation: a view change after release drops the kept drag names; they would not
    // fit the new view. Nothing labels the new view until it reaches refinement.
    static void release_then_wheel(Display* display, const Scene& scene, ElevationPacks& packs,
                                   int depth) {
        Options options;
        options.width = kW;
        options.height = kH;
        App app(display, scene, packs, options);
        start_scene(app);
        app.model_.view.country_names = true;
        app.model_.view.city_names = true;
        start_drag(app);
        CHECK(diff_count(window(app), native(app)) > 0);
        release(app, Arm::P);
        CHECK(app.keeping_released_names());
        CHECK(diff_count(window(app), native(app)) > 0);
        app.apply(Wheel{now_ms(), 1});
        render(app);
        CHECK(!app.keeping_released_names() && !labels_ready(app.model_));
        CHECK(diff_count(window(app), native(app)) == 0); // the kept names are gone
        line((std::string("d") + std::to_string(depth) + ".names-release.wheel").c_str(), "1");
    }

    // No approved frame: nothing was presented. `held` adds a paused drag with refinement advanced
    // into the live buffer; `flag_clear` forces the state the production guard normally excludes
    // (no approved frame and no pending redraw), so the held-repaint branch itself is exercised.
    static void no_approved(Display* display, const Scene& scene, ElevationPacks& packs, Arm arm,
                            bool held, bool flag_clear, int depth) {
        const std::string tag =
            tag_of(depth, held ? (flag_clear ? "S0held-noflag" : "S0held") : "S0idle", arm);
        Options options;
        options.width = kW;
        options.height = kH;
        App app(display, scene, packs, options);
        start_scene(app);
        CHECK(!app.frame_valid_);
        if (held) {
            const std::uint64_t base = 100000;
            app.apply(Tick{base});
            app.apply(PointerDown{base + 1, 100.0, 75.0});
            app.apply(PointerMove{base + 10, 120.0, 85.0});
            app.apply(Tick{base + 10 + kDragPauseMs});
            app.apply(Tick{base + 10 + kDragPauseMs + kRefineDelayMs});
            CHECK(app.runner_.active() && presentation_held(app.model_));
            for (int i = 0; i < 200 && app.runner_.active(); ++i)
                app.refine_step();
        }
        if (flag_clear)
            app.need_redraw_ = false;
        const Pixels live_px = live(app, true);
        const auto live_nonbg =
            live_px.size() -
            static_cast<std::size_t>(std::count(live_px.begin(), live_px.end(), background(app)));
        CHECK(live_nonbg > 0); // there are live pixels that must not appear
        clear_window(app);
        CHECK(all_background(window(app), background(app)));
        const auto c = drain(app, arm);
        const Pixels r = window(app);
        line((tag + ".uploads_during_expose").c_str(), n(c.uploads));
        line((tag + ".resends_during_expose").c_str(), n(c.presents - c.uploads));
        if (arm == Arm::P) {
            CHECK(c.uploads == 0 && c.presents == 0);
            CHECK(all_background(r, background(app)));
        } else {
            CHECK(diff_count(r, live_px) == 0); // the control shows the live pixels
        }
    }

    // --- #263 lifecycle: turn -> pause -> held toggle -> uncover -> release. ---
    // `Stage` says how far the held drag got when the toggle arrives. Moving: no pause, nothing
    // refined. Start: refinement started, no step yet, so only the toggle puts the working frame
    // ahead. Mid: substantial unfinished refinement. Tail: refinement finished while held.
    enum class Stage : std::uint8_t { Moving, Start, Mid, Tail };
    // `Toggle` is how the setting changes. Real: the production event (a 'd' key press, a click on
    // a toolbar name box). Convert: the pre-#263 reshow, which converted the live frame (negative
    // control). Unmarked: the pre-fix name toggle, which changed the setting and nothing else
    // (negative control).
    enum class Toggle : std::uint8_t { Real, Convert, Unmarked };
    enum class What : std::uint8_t { Night, CountryNames };
    static const char* stage_name(Stage v) {
        switch (v) {
        case Stage::Moving:
            return "moving";
        case Stage::Start:
            return "start";
        case Stage::Mid:
            return "mid";
        case Stage::Tail:
            return "tail";
        }
        return "?";
    }
    static const char* toggle_name(Toggle t) {
        switch (t) {
        case Toggle::Real:
            return "real";
        case Toggle::Convert:
            return "ctl-convert";
        case Toggle::Unmarked:
            return "ctl-unmarked";
        }
        return "?";
    }
    static void send_key(App& app, KeySym sym) {
        XEvent ev{};
        ev.xkey.type = KeyPress;
        ev.xkey.display = app.dpy_;
        ev.xkey.window = app.win_;
        ev.xkey.keycode = XKeysymToKeycode(app.dpy_, sym);
        XSendEvent(app.dpy_, app.win_, False, KeyPressMask, &ev);
    }
    static void click_country_names(App& app) {
        XEvent ev{};
        ev.xbutton.type = ButtonPress;
        ev.xbutton.display = app.dpy_;
        ev.xbutton.window = app.toolbar_;
        ev.xbutton.button = Button1;
        ev.xbutton.x = 20;
        ev.xbutton.y = kToolbarHeight + 10;
        XSendEvent(app.dpy_, app.toolbar_, False, ButtonPressMask, &ev);
    }
    // Runs refinement while held as `stage` asks. Returns false if the state was not reached.
    static bool hold_to(App& app, Stage stage, Pixels& r0, Pixels& n0) {
        render(app);
        const std::uint64_t base = 100000;
        app.apply(Tick{base});
        app.apply(PointerDown{base + 1, 100.0, 75.0});
        app.apply(PointerMove{base + 10, 120.0, 85.0});
        CHECK(presentation_held(app.model_));
        render(app); // the moving frame: approved
        r0 = window(app);
        n0 = native(app);
        CHECK(diff_count(r0, n0) == 0);
        if (stage == Stage::Moving)
            return presentation_held(app.model_) && app.model_.stage == QualityStage::Moving;
        app.apply(Tick{base + 10 + kDragPauseMs});
        app.apply(Tick{base + 10 + kDragPauseMs + kRefineDelayMs});
        if (!app.runner_.active() || !presentation_held(app.model_))
            return false;
        // Mid: at least six bands withheld, as in enter_hold, with the job still running.
        const auto bands0 = app.refine_bands_;
        for (std::size_t guard = 0; stage != Stage::Start && app.runner_.active(); ++guard) {
            app.refine_step();
            if (stage == Stage::Mid && app.refine_bands_ - bands0 >= 6)
                break;
            if (guard > 2000000)
                return false;
        }
        if (stage == Stage::Mid) {
            const std::size_t threshold =
                std::max<std::size_t>(64, static_cast<std::size_t>(kW) * kH / 200);
            CHECK(diff_count(live(app, true), n0) >= threshold); // substantially ahead
        }
        return stage == Stage::Tail ? !app.runner_.active() : app.runner_.active();
    }

    static void lifecycle(Display* display, const Scene& scene, ElevationPacks& packs, What what,
                          Stage stage, Toggle toggle, int depth) {
        const std::string tag = std::string("d") + std::to_string(depth) + ".life." +
                                (what == What::Night ? "night." : "names.") + stage_name(stage) +
                                "." + toggle_name(toggle);
        Options options;
        options.width = kW;
        options.height = kH;
        App app(display, scene, packs, options);
        start_scene(app); // both name layers off; Night off
        if (what == What::CountryNames && app.label_gc_ == nullptr) {
            line((tag + ".skipped_no_label_font").c_str(), "1");
            return;
        }
        CHECK(!app.model_.view.night);
        Pixels r0, n0;
        const bool reached = hold_to(app, stage, r0, n0);
        CHECK(reached);
        if (!reached)
            return;
        const auto generation = app.model_.generation;
        const auto* job = app.runner_.job();
        const double progress = job != nullptr ? job->progress() : -1.0;
        const auto f_before = fb_hash(app);
        const auto renders = app.t_.render_ms.size();
        const auto labels0 = app.labels_drawn_;
        const auto c0 = counts(app);

        const Pixels box0 = toolbar_names_box(app);
        // The toggle, while held. The requested setting changes at once in every arm.
        switch (toggle) {
        case Toggle::Real:
            if (what == What::Night)
                send_key(app, XK_d);
            else
                click_country_names(app);
            drain(app, Arm::P);
            break;
        case Toggle::Convert:
        case Toggle::Unmarked:
            if (what == What::Night)
                app.model_.view.night = !app.model_.view.night;
            else
                app.model_.view.country_names = !app.model_.view.country_names;
            if (toggle == Toggle::Convert)
                app.upload(0, app.fb_->height());
            break;
        }
        CHECK(what == What::Night ? app.model_.view.night : app.model_.view.country_names);
        const Pixels after_toggle = window(app);
        const auto c1 = counts(app);
        line((tag + ".uploads_on_toggle").c_str(), n(c1.uploads - c0.uploads));
        line((tag + ".D_toggle_vs_approved").c_str(), n(diff_count(after_toggle, r0)));
        // The composed working frame with the new setting differs from the approved image, so the
        // checks below cannot pass by coincidence (names: labels are not part of the composed
        // frame; their draws are counted instead).
        const Pixels live_now = live(app, true);
        if (what == What::Night)
            CHECK(diff_count(live_now, r0) > 0);
        if (toggle == Toggle::Convert) {
            if (what == What::Night)
                CHECK(diff_count(after_toggle, r0) > 0); // the control shows unapproved pixels
        } else {
            CHECK(c1.uploads == c0.uploads);
            CHECK(diff_count(after_toggle, r0) == 0);
            CHECK(app.labels_drawn_ == labels0);
        }
        if (toggle == Toggle::Real)
            CHECK(app.upload_dirty_); // marked ahead of the approved image
        // The toolbar shows the requested setting at once, while the globe keeps the approved
        // image. Unmarked flips the flag without the handler, so its box must not change: the
        // check can tell a redrawn toolbar from a stale one. Night has no toolbar box (#263
        // review).
        const auto d_box = diff_count(toolbar_names_box(app), box0);
        line((tag + ".D_toolbar_names_box").c_str(), n(d_box));
        if (what == What::CountryNames && toggle == Toggle::Real)
            CHECK(d_box > 0);
        if (what == What::Night || toggle == Toggle::Unmarked)
            CHECK(d_box == 0);

        // Uncover while still held: the approved image again, not the toggle and not live work.
        clear_window(app);
        CHECK(all_background(window(app), background(app)));
        const auto cu = drain(app, Arm::P);
        CHECK(cu.exposes == 1 && cu.uploads == 0);
        const Pixels uncovered = window(app);
        line((tag + ".D_uncover_vs_approved").c_str(), n(diff_count(uncovered, r0)));
        if (toggle != Toggle::Convert) {
            CHECK(diff_count(uncovered, r0) == 0);
            CHECK(app.labels_drawn_ == labels0); // held: no names over the approved image
            if (what == What::Night)
                CHECK(diff_count(uncovered, live_now) > 0);
        }
        // Nothing about the job or the view moved.
        CHECK(app.model_.generation == generation && app.runner_.job() == job);
        if (job != nullptr && stage != Stage::Tail)
            CHECK(app.runner_.job()->progress() == progress);
        CHECK(fb_hash(app) == f_before);
        CHECK(app.t_.render_ms.size() == renders);

        // Release.
        const auto cr0 = counts(app);
        const auto labels_before_release = app.labels_drawn_;
        release(app, Arm::P);
        const auto cr1 = counts(app);
        const Pixels released = window(app);
        const Pixels expected = live(app, true);
        const auto uploads_on_release = cr1.uploads - cr0.uploads;
        const auto rerenders = app.t_.render_ms.size() - renders;
        const auto names_drawn = app.labels_drawn_ - labels_before_release;
        line((tag + ".uploads_on_release").c_str(), n(uploads_on_release));
        line((tag + ".renders_on_release").c_str(), n(rerenders));
        line((tag + ".labels_drawn_on_release").c_str(), n(names_drawn));
        line((tag + ".D_release_vs_expected").c_str(), n(diff_count(released, expected)));
        if (stage != Stage::Moving) {
            // A paused release keeps the generation and the job, and renders nothing.
            CHECK(app.model_.generation == generation && app.runner_.job() == job);
            CHECK(rerenders == 0);
        }
        // At Start only the toggle is ahead (no band yet), so only there can a missing mark show.
        // Names cannot discriminate since drag-frame country names (#346): every release of a
        // drag that shows names publishes once to swap in the released view's set, so an
        // unmarked names toggle is published too. Night still discriminates.
        const bool discriminating =
            toggle == Toggle::Unmarked && stage == Stage::Start && what == What::Night;
        if (toggle == Toggle::Real || (toggle == Toggle::Unmarked && !discriminating)) {
            // Published at release, once, with the requested setting, even after the job
            // finished. From a pause the publication is the retained frame's upload; from Moving
            // it is the settle render's own upload, and the release adds none of its own.
            CHECK(uploads_on_release == 1);
            CHECK(rerenders == (stage == Stage::Moving ? 1U : 0U));
            if (what == What::Night) {
                CHECK(diff_count(released, expected) == 0);
                CHECK(diff_count(released, r0) > 0);
            } else if (stage != Stage::Moving) {
                CHECK(names_drawn > 0); // a release from Moving waits for Refine to show names
            }
        } else if (discriminating) {
            // Negative control: without the mark nothing is ahead, so release publishes nothing
            // and the requested setting is not on screen.
            CHECK(uploads_on_release == 0 && rerenders == 0);
            CHECK(diff_count(released, r0) == 0);
            if (what == What::CountryNames)
                CHECK(names_drawn == 0);
        }
    }

    // Country names shown on the held drag's approved frame (#346), then turned off while held
    // (#263 with #400): an uncover still shows the approved names, and release takes them away.
    static void held_names_off(Display* display, const Scene& scene, ElevationPacks& packs,
                               int depth) {
        const std::string tag = std::string("d") + std::to_string(depth) + ".names_off";
        Options options;
        options.width = kW;
        options.height = kH;
        App app(display, scene, packs, options);
        start_scene(app);
        if (app.label_gc_ == nullptr) {
            line((tag + ".skipped_no_label_font").c_str(), "1");
            return;
        }
        app.model_.view.country_names = true;
        Pixels r0, n0;
        const std::uint64_t base = 100000;
        render(app);
        app.apply(Tick{base});
        app.apply(PointerDown{base + 1, 100.0, 75.0});
        app.apply(PointerMove{base + 10, 120.0, 85.0});
        CHECK(presentation_held(app.model_));
        const auto drawn0 = app.labels_drawn_;
        render(app); // the moving frame with its drag names: approved
        r0 = window(app);
        n0 = native(app); // the packed image, without the names drawn over it
        const auto names_on_approved = app.labels_drawn_ - drawn0;
        line((tag + ".names_on_approved").c_str(), n(names_on_approved));
        CHECK(names_on_approved > 0);
        CHECK(diff_count(r0, n0) > 0); // the names are on the window, not in the packed image

        click_country_names(app); // off, while held
        drain(app, Arm::P);
        CHECK(!app.model_.view.country_names);
        CHECK(diff_count(window(app), r0) == 0); // the toggle shows nothing yet

        clear_window(app);
        const auto before_uncover = app.labels_drawn_;
        const auto cu = drain(app, Arm::P);
        CHECK(cu.exposes == 1 && cu.uploads == 0);
        const Pixels uncovered = window(app);
        line((tag + ".D_uncover_vs_approved").c_str(), n(diff_count(uncovered, r0)));
        CHECK(diff_count(uncovered, r0) == 0); // the approved names came back
        CHECK(app.labels_drawn_ - before_uncover == names_on_approved);

        release(app, Arm::P);
        const Pixels released = window(app);
        line((tag + ".D_release_vs_approved").c_str(), n(diff_count(released, r0)));
        CHECK(diff_count(released, r0) > 0); // the names are gone
        CHECK(!app.labels_shown_);
    }

    // A toggle made while held before refinement starts (during the drag pause), released before
    // the first band (#400 review). Starting the job must keep the toggle's mark: no band has been
    // withheld yet, so the mark is the only record that the working frame is ahead.
    static void toggle_before_refine(Display* display, const Scene& scene, ElevationPacks& packs,
                                     What what, int depth) {
        const std::string tag = std::string("d") + std::to_string(depth) + ".prestart." +
                                (what == What::Night ? "night" : "names");
        Options options;
        options.width = kW;
        options.height = kH;
        App app(display, scene, packs, options);
        start_scene(app);
        if (what == What::CountryNames && app.label_gc_ == nullptr) {
            line((tag + ".skipped_no_label_font").c_str(), "1");
            return;
        }
        render(app);
        const std::uint64_t base = 100000;
        app.apply(Tick{base});
        app.apply(PointerDown{base + 1, 100.0, 75.0});
        app.apply(PointerMove{base + 10, 120.0, 85.0});
        render(app); // the moving frame: approved
        const Pixels r0 = window(app);
        app.apply(Tick{base + 10 + kDragPauseMs}); // paused: Settle, no job yet
        CHECK(presentation_held(app.model_) && !app.runner_.active());
        if (what == What::Night)
            send_key(app, XK_d);
        else
            click_country_names(app);
        drain(app, Arm::P);
        CHECK(app.upload_dirty_);
        const auto jobs = app.refinement_jobs_;
        const auto bands = app.refine_bands_;
        app.apply(Tick{base + 10 + kDragPauseMs + kRefineDelayMs}); // the job starts, still held
        CHECK(app.refinement_jobs_ == jobs + 1 && app.runner_.active());
        CHECK(presentation_held(app.model_) && app.refine_bands_ == bands);
        line((tag + ".mark_after_start").c_str(), n(app.upload_dirty_ ? 1 : 0));
        CHECK(app.upload_dirty_); // still ahead of the approved image
        CHECK(diff_count(window(app), r0) == 0);
        const auto c0 = counts(app);
        const auto renders = app.t_.render_ms.size();
        const auto labels_before = app.labels_drawn_;
        release(app, Arm::P);
        const auto uploads = counts(app).uploads - c0.uploads;
        line((tag + ".uploads_on_release").c_str(), n(uploads));
        CHECK(app.refine_bands_ == bands); // released before the first band
        CHECK(uploads == 1 && app.t_.render_ms.size() == renders);
        if (what == What::Night) {
            const Pixels released = window(app);
            CHECK(diff_count(released, live(app, true)) == 0);
            CHECK(diff_count(released, r0) > 0);
        } else {
            CHECK(app.labels_drawn_ > labels_before);
        }
    }

    // A conversion that fails leaves the approved image in place and is not counted as shown
    // (#263 review). Unreachable in production (make_buffers() validates the format and sizes the
    // image with the frame); injected here by making the format unsupported for one upload.
    static void convert_failure(Display* display, const Scene& scene, ElevationPacks& packs) {
        Options options;
        options.width = kW;
        options.height = kH;
        App app(display, scene, packs, options);
        start_scene(app);
        render(app);
        // Into Refine with country names on, so the next upload has a label placement due.
        app.apply(Tick{100000});
        app.apply(Tick{100000 + kSettleDelayMs});
        app.apply(Tick{100000 + kSettleDelayMs + kRefineDelayMs});
        CHECK(app.model_.stage == QualityStage::Refine);
        render(app);
        app.model_.view.country_names = app.label_gc_ != nullptr;
        const bool placement_due =
            app.labels_wanted() && !app.placement_.valid_for(app.label_key());
        CHECK(placement_due || app.label_gc_ == nullptr);
        const Pixels w0 = window(app);
        const Pixels n0 = native(app);
        const auto c0 = counts(app);
        app.model_.view.night = !app.model_.view.night; // the next good upload must look different
        const PixelFormat good = app.format_;
        app.format_.bits_per_pixel = 0;
        app.tip_visible_ = true; // as if a tooltip were on the window: it still is after a failure
        const auto placements = app.label_placements_;
        app.upload(0, app.fb_->height());
        app.format_ = good;
        CHECK(app.convert_failures_ == 1);
        CHECK(app.tip_visible_ && app.label_placements_ == placements);
        app.tip_visible_ = false;
        CHECK(app.upload_dirty_); // the work is still ahead of what is shown
        CHECK(counts(app).uploads == c0.uploads && counts(app).presents == c0.presents);
        CHECK(diff_count(window(app), w0) == 0);
        CHECK(diff_count(native(app), n0) == 0);
        // Control: the same upload with the real format publishes the change.
        app.upload(0, app.fb_->height());
        CHECK(!app.upload_dirty_ && app.convert_failures_ == 1);
        CHECK(counts(app).uploads == c0.uploads + 1);
        CHECK(app.label_placements_ == placements + (placement_due ? 1U : 0U));
        CHECK(diff_count(window(app), w0) > 0);
    }

    // OBSERVATIONS ONLY (no CHECK): related hazards the fix does not address.
    static void observe(Display* display, const Scene& scene, ElevationPacks& packs, int depth) {
        Options options;
        options.width = kW;
        options.height = kH;
        {
            App app(display, scene, packs, options);
            start_scene(app);
            Held s;
            if (!enter_hold(app, Variant::Mid, s, "obs.reshow"))
                return;
            // a keyboard overlay toggle is possible during a drag
            app.apply(SetShown{Shown::Night, !app.model_.view.night});
            const Pixels w = window(app);
            // #263: the held reshow defers; the approved image stays, the live one does not show.
            CHECK(diff_count(w, s.r0) == 0);
            CHECK(diff_count(w, live(app, true)) > 0);
            line(
                (std::string("d") + std::to_string(depth) + ".obs.reshow_during_hold.D_vs_approved")
                    .c_str(),
                n(diff_count(w, s.r0)));
            line((std::string("d") + std::to_string(depth) + ".obs.reshow_during_hold.D_vs_live")
                     .c_str(),
                 n(diff_count(w, live(app, true))));
        }
        {
            App app(display, scene, packs, options); // not held: row-partial band uploads
            start_scene(app);
            render(app);
            app.apply(Tick{1000});
            app.apply(Tick{1150});
            app.apply(Tick{1151});
            std::size_t seen = 0, differing = 0, max_diff = 0;
            for (std::size_t i = 0; i < 200000 && app.runner_.active() && seen < 12; ++i) {
                app.next_upload_ms_ = 0;
                const auto before = counts(app).uploads;
                app.refine_step();
                if (counts(app).uploads != before) {
                    ++seen;
                    const auto d = diff_count(window(app), native(app));
                    differing += d > 0;
                    max_diff = std::max(max_diff, d);
                }
            }
            const std::string p = std::string("d") + std::to_string(depth) + ".obs.partial_rows.";
            line((p + "band_uploads_checked").c_str(), n(seen));
            line((p + "uploads_where_window_differs_from_native").c_str(), n(differing));
            line((p + "max_px_window_vs_native").c_str(), n(max_diff));
        }
    }
};
// NOLINTEND(bugprone-unchecked-optional-access)
} // namespace

// With the argument `held-toggles`, runs only the #263 lifecycle scenarios (a separate ctest
// entry, so each stays within its time limit); otherwise the held-expose scenarios.
int main(int argc, char** argv) {
    const bool toggles = argc > 1 && std::strcmp(argv[1], "held-toggles") == 0;
    auto* display = XOpenDisplay(nullptr);
    if (display == nullptr)
        return 2;
    const auto atlas = Atlas::parse(kEmbeddedAtlasData, kEmbeddedAtlasSize);
    const auto scene = atlas ? Scene::create(*atlas) : std::nullopt;
    ElevationPacks packs;
    if (!scene || !packs.initialize(kEmbeddedElevationData, kEmbeddedElevationSize))
        return 2;
    const int depth = DefaultDepth(display, DefaultScreen(display));
    if (toggles) {
        using S = AfTest::Stage;
        using T = AfTest::Toggle;
        using W = AfTest::What;
        for (const W what : {W::Night, W::CountryNames}) {
            for (const S stage : {S::Moving, S::Start, S::Mid, S::Tail})
                AfTest::lifecycle(display, *scene, packs, what, stage, T::Real, depth);
            for (const S stage : {S::Start, S::Tail})
                AfTest::lifecycle(display, *scene, packs, what, stage, T::Unmarked, depth);
        }
        for (const S stage : {S::Start, S::Mid, S::Tail})
            AfTest::lifecycle(display, *scene, packs, W::Night, stage, T::Convert, depth);
        for (const W what : {W::Night, W::CountryNames})
            AfTest::toggle_before_refine(display, *scene, packs, what, depth);
        AfTest::held_names_off(display, *scene, packs, depth);
        XCloseDisplay(display);
        return TEST_MAIN_RESULT();
    }
    for (const Variant variant : {Variant::Min, Variant::Mid, Variant::Tail})
        for (const Arm arm : {Arm::Idle, Arm::P, Arm::L})
            AfTest::run(display, *scene, packs, arm, variant, depth);
    // Production verification mode (--verify-pixels) must not call a held repaint a mismatch.
    AfTest::run(display, *scene, packs, Arm::P, Variant::Mid, depth, true);
    AfTest::release_with_names(display, *scene, packs, depth, true, Variant::Mid);
    AfTest::release_with_names(display, *scene, packs, depth, false, Variant::Tail);
    AfTest::release_then_wheel(display, *scene, packs, depth);
    AfTest::release_with_names(display, *scene, packs, depth, true, std::nullopt);
    AfTest::release_with_names(display, *scene, packs, depth, false, std::nullopt);
    for (const Arm arm : {Arm::P, Arm::L}) {
        AfTest::no_approved(display, *scene, packs, arm, false, false, depth);
        AfTest::no_approved(display, *scene, packs, arm, true, false, depth);
        AfTest::no_approved(display, *scene, packs, arm, true, true, depth);
    }
    AfTest::convert_failure(display, *scene, packs);
    AfTest::observe(display, *scene, packs, depth);
    XCloseDisplay(display);
    return TEST_MAIN_RESULT();
}
