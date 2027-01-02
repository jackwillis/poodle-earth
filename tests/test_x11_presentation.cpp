// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// The window goes from one complete picture to the next, with nothing in between (#457).
//
// Xlib calls a hook after every function that sends a request (XSetAfterFunction). The hook here
// waits for the server and reads the window through a second connection, so the test sees every
// state the window passes through, whichever drawing calls the adapter uses. While the adapter
// shows one frame, each state must be the picture before or the picture after. A globe without its
// names is neither. No timing is involved.
//
// The control draws the same frames directly on the window, as the adapter does when the server
// refuses the off-screen pixmap: there the hook must see unfinished pictures, and the finished
// pictures must be the same pixels as the composed ones.
//
// Like test_x11_approved_repaint, private members are opened after the library headers.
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

// Linker --wrap requires these exact symbol names.
// NOLINTNEXTLINE(bugprone-reserved-identifier)
extern "C" Pixmap __real_XCreatePixmap(Display*, Drawable, unsigned, unsigned, unsigned);
// NOLINTNEXTLINE(bugprone-reserved-identifier)
extern "C" int __real_XFreePixmap(Display*, Pixmap);

namespace {
bool refuse_pixmap = false;
int live_pixmaps = 0;
unsigned pixmap_requests = 0;
} // namespace

// A refusal is a real one: the server answers BadAlloc for a side above 32767, and as always the
// error arrives later than the call that caused it.
// NOLINTNEXTLINE(bugprone-reserved-identifier)
extern "C" Pixmap __wrap_XCreatePixmap(Display* d, Drawable on, unsigned w, unsigned h,
                                       unsigned depth) {
    ++pixmap_requests;
    if (refuse_pixmap)
        return __real_XCreatePixmap(d, on, 40000, 40000, depth);
    ++live_pixmaps;
    return __real_XCreatePixmap(d, on, w, h, depth);
}
// NOLINTNEXTLINE(bugprone-reserved-identifier)
extern "C" int __wrap_XFreePixmap(Display* d, Pixmap pixmap) {
    --live_pixmaps;
    return __real_XFreePixmap(d, pixmap);
}
// Night shading follows the clock; the two sessions compared below must see the same Sun.
// NOLINTNEXTLINE(bugprone-reserved-identifier)
extern "C" std::time_t __wrap_time(std::time_t* out) {
    constexpr std::time_t kFixed = 1'800'000'000;
    if (out != nullptr)
        *out = kFixed;
    return kFixed;
}

namespace {
constexpr int kW = 400, kH = 300;
using Pixels = std::vector<std::uint32_t>;

Pixels read(Display* display, Drawable from, int w, int h) {
    Pixels out;
    XImage* image = XGetImage(display, from, 0, 0, static_cast<unsigned>(w),
                              static_cast<unsigned>(h), AllPlanes, ZPixmap);
    CHECK(image != nullptr);
    if (image == nullptr)
        return out;
    // Runs after every request, so a frame with many names reads the window many times. Under the
    // sanitizers a push_back per pixel cost most of the test.
    out.resize(static_cast<std::size_t>(w) * static_cast<std::size_t>(h));
    std::uint32_t* next = out.data();
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            *next++ = static_cast<std::uint32_t>(XGetPixel(image, x, y));
    XDestroyImage(image);
    return out;
}

// Every distinct state of the watched window since start(), in order.
struct Watch {
    Display* reader = nullptr;
    Window window = 0;
    int w = 0, h = 0;
    bool busy = false;
    bool requested = false; // a request went out since the last watched() began
    std::vector<Pixels> states;
};
Watch watch;

int after_request(Display* display) {
    if (watch.busy)
        return 0;
    watch.requested = true;
    watch.busy = true; // XSync below calls this hook too
    XSync(display, False);
    Pixels now = read(watch.reader, watch.window, watch.w, watch.h);
    if (watch.states.empty() || watch.states.back() != now)
        watch.states.push_back(std::move(now));
    watch.busy = false;
    return 0;
}

// The states of the window while `act` runs: the one before it first, the last one last.
// `keep_last` starts from the last state seen; right only if nothing was drawn since.
template <class F> const std::vector<Pixels>& watched(App& app, bool keep_last, F&& act) {
    if (keep_last && !watch.states.empty()) {
        watch.states.erase(watch.states.begin(), watch.states.end() - 1);
    } else {
        XSync(app.dpy_, False);
        watch.window = app.win_;
        watch.w = app.model_.camera.width;
        watch.h = app.model_.camera.height;
        watch.states.assign(1, read(watch.reader, watch.window, watch.w, watch.h));
    }
    watch.requested = false;
    XSetAfterFunction(app.dpy_, after_request);
    act();
    XSetAfterFunction(app.dpy_, nullptr);
    if (watch.requested) {
        XSync(app.dpy_, False);
        Pixels last = read(watch.reader, watch.window, watch.w, watch.h);
        if (watch.states.back() != last)
            watch.states.push_back(std::move(last));
    }
    return watch.states;
}

// The two view settings the session changes, without showing anything yet.
void set_names(App& app, bool on) {
    app.model_.view.country_names = app.model_.view.city_names = on;
}
void toggle_night(App& app) {
    app.model_.view.night = !app.model_.view.night;
}

void drain(App& app) {
    XSync(app.dpy_, False);
    while (XPending(app.dpy_) > 0) {
        XEvent event{};
        XNextEvent(app.dpy_, &event);
        CHECK(!app.handle(event));
    }
}
void render(App& app) {
    if (app.need_redraw_) {
        app.present();
        app.need_redraw_ = false;
    }
}

std::uint64_t hash(const Pixels& pixels) {
    std::uint64_t h = 1469598103934665603ULL;
    for (const auto p : pixels)
        h = (h ^ p) * 1099511628211ULL;
    return h;
}

struct Run {
    std::vector<const char*> names;
    std::vector<std::uint64_t> frames; // the finished picture after each step, hashed
    std::size_t unfinished = 0; // window states that were neither the old nor the new picture
    std::size_t frames_with_names = 0;
    std::size_t refine_frames = 0;     // frames shown by refinement
    std::size_t names_across_rows = 0; // names redrawn by the partial-row uploads
};

// One step of a session. The window may change once for each frame the adapter counts as shown.
// `keep_last`: see watched().
template <class F>
void step(App& app, Run& run, const char* name, F&& act, bool keep_last = false) {
    const auto drawn = app.labels_drawn_;
    const auto presented = app.t_.present_ms.size();
    const auto& states = watched(app, keep_last, act);
    if (!watch.requested)
        return; // nothing was sent, so nothing changed
    const auto changes = states.size() - 1;
    const auto shown = app.t_.present_ms.size() - presented;
    if (changes > shown) {
        run.unfinished += changes - shown;
        if (app.canvas_ != 0)
            std::printf("%s: %zu window states for %zu frames\n", name, changes, shown);
    }
    run.frames_with_names += app.labels_drawn_ != drawn ? 1 : 0;
    run.frames.push_back(hash(states.back()));
    run.names.emplace_back(name);
    if (app.canvas_ != 0) // the pixmap is the picture on the window, in every row
        CHECK(read(app.dpy_, app.canvas_, app.model_.camera.width, app.model_.camera.height) ==
              states.back());
}

// Drags, pauses, releases, refines and repaints with names on. `direct` is the control.
Run session(Display* display, const Scene& scene, ElevationPacks& packs, bool direct) {
    Run run;
    Options options;
    options.width = kW;
    options.height = kH;
    refuse_pixmap = direct;
    App app(display, scene, packs, options);
    CHECK(app.init());
    refuse_pixmap = false;
    CHECK((app.canvas_ == 0) == direct);
    CHECK(app.label_gc_ != nullptr); // without a label font this test would prove nothing
    if (app.label_gc_ == nullptr)
        return run;
    XMoveWindow(display, app.win_, 0, 0);
    XMoveWindow(display, app.toolbar_, kW + StyleWindow::kWidth + 10, 0);
    drain(app);
    set_names(app, true);
    render(app);

    const std::uint64_t base = 100000;
    app.apply(Tick{base});
    app.apply(PointerDown{base + 1, 150.0, 120.0});
    for (int i = 1; i <= 9; ++i) { // past two label selections, with reattached names between
        app.apply(
            PointerMove{base + static_cast<std::uint64_t>(10 * i), 150.0 + 9 * i, 120.0 + 4 * i});
        CHECK(presentation_held(app.model_) && app.need_redraw_);
        step(app, run, "drag", [&] { render(app); });
    }
    CHECK(run.frames_with_names == 9); // every drag frame carried names

    // Uncovered while held: the approved picture comes back in one piece over the background.
    const auto approved = run.frames.back();
    XClearArea(display, app.win_, 0, 0, 0, 0, True);
    XSync(display, False);
    step(app, run, "held repaint", [&] { drain(app); });
    CHECK(run.frames.back() == approved);

    // Released from a pause: the names of the released view replace the drag's.
    const std::uint64_t paused = base + 90 + kDragPauseMs;
    app.apply(Tick{paused});
    app.apply(Tick{paused + kRefineDelayMs});
    CHECK(app.runner_.active());
    step(app, run, "release", [&] { app.apply(PointerUp{paused + kRefineDelayMs + 1}); });

    // Refinement, over terrain that sharpens under the names.
    for (unsigned guard = 0; app.runner_.active() && guard < 200000; ++guard) {
        app.next_upload_ms_ = 0; // show every band, whatever the clock says
        const auto presented = app.t_.present_ms.size();
        step(app, run, "refine", [&] { app.refine_step(); }, true);
        run.refine_frames += app.t_.present_ms.size() - presented;
    }
    CHECK(!app.runner_.active());

    // Some rows at a time, as refinement without elevation data does: names cross the row bounds.
    toggle_night(app); // so every row changes
    for (int row = 0; row < kH; row += 50) {
        const auto erased = app.labels_erased_;
        step(app, run, "rows", [&] { app.upload(row, row + 50); });
        run.names_across_rows += app.labels_erased_ - erased;
    }
    const auto by_rows = run.frames.back();
    step(app, run, "the same, whole", [&] { app.upload(0, kH); });
    CHECK(run.frames.back() == by_rows);

    // Names first shown by a partial upload: those outside its rows must reach the window too.
    set_names(app, false);
    step(app, run, "names off", [&] { app.reshow(); });
    set_names(app, true);
    step(app, run, "names on with a few rows", [&] { app.upload(0, 8); });
    const auto few_rows = run.frames.back();
    step(app, run, "names on, whole", [&] { app.upload(0, kH); });
    CHECK(run.frames.back() == few_rows);

    // A selected city: the pointer and the names around it change together.
    std::optional<std::uint32_t> city;
    for (std::uint32_t id = 0; app.places_ && !city && id < app.places_->count(); ++id)
        if (to_camera_space(app.model_.camera, to_unit_vector(app.places_->point(id))).z > 0.8)
            city = id;
    CHECK(city.has_value());
    const auto unselected = run.frames.back();
    app.model_.selection = Selection{Selection::Kind::Place, city.value_or(0)};
    step(app, run, "select a city", [&] { app.reshow(); });
    CHECK(run.frames.back() != unselected);
    app.apply(Wheel{paused + 100000, 1});
    step(app, run, "zoom", [&] { render(app); });

    // The copies must not queue NoExpose events: each would wake the event loop.
    XSync(display, False);
    XEvent event{};
    CHECK(!XCheckTypedEvent(display, NoExpose, &event));
    CHECK(!XCheckTypedEvent(display, GraphicsExpose, &event));
    return run;
}

void resize(App& app, int w, int h) {
    XResizeWindow(app.dpy_, app.win_, static_cast<unsigned>(w + StyleWindow::kWidth),
                  static_cast<unsigned>(h));
    drain(app);
    render(app);
}

// A refused pixmap costs the off-screen step and nothing else: the resize is accepted, the picture
// is the same, and the next size tries again.
void refusal(Display* display, const Scene& scene, ElevationPacks& packs) {
    Options options;
    options.width = kW;
    options.height = kH;
    {
        App app(display, scene, packs, options);
        CHECK(app.init() && app.canvas_ != 0 && live_pixmaps == 1);
        XMoveWindow(display, app.win_, 0, 0);
        drain(app);
        set_names(app, true);
        render(app);
        resize(app, 420, 310);
        CHECK(app.canvas_ != 0 && live_pixmaps == 1); // the old one is gone
        const Pixels composed = read(display, app.win_, 420, 310);
        resize(app, kW, kH);

        refuse_pixmap = true;
        const auto requests = pixmap_requests;
        resize(app, 420, 310);
        CHECK(pixmap_requests == requests + 1);
        CHECK(app.canvas_ == 0 && live_pixmaps == 0);
        CHECK(app.model_.camera.width == 420 && app.model_.camera.height == 310);
        CHECK(app.frame_valid_ && read(display, app.win_, 420, 310) == composed);
        XClearArea(display, app.win_, 0, 0, 0, 0, True);
        drain(app); // repaints work without it
        CHECK(read(display, app.win_, 420, 310) == composed);
        CHECK(pixmap_requests == requests + 1); // no retry at the same size
        refuse_pixmap = false;

        resize(app, kW, kH);
        CHECK(app.canvas_ != 0 && live_pixmaps == 1);
        CHECK(read(display, app.canvas_, kW, kH) == read(display, app.win_, kW, kH));
    }
    CHECK(live_pixmaps == 0);
    XSync(display, False); // an error from the destructor would end the test here
}
} // namespace

int main() {
    Display* display = XOpenDisplay(nullptr);
    watch.reader = XOpenDisplay(nullptr);
    if (display == nullptr || watch.reader == nullptr)
        return 2;
    const auto atlas = Atlas::parse(kEmbeddedAtlasData, kEmbeddedAtlasSize);
    const auto scene = atlas ? Scene::create(*atlas) : std::nullopt;
    ElevationPacks packs;
    if (!scene || !packs.initialize(kEmbeddedElevationData, kEmbeddedElevationSize))
        return 2;
    const Run composed = session(display, *scene, packs, false);
    const Run direct = session(display, *scene, packs, true);
    std::printf(
        "composed: %zu steps, %zu with names, %zu refinement frames, %zu unfinished states\n"
        "direct:   %zu steps, %zu with names, %zu refinement frames, %zu unfinished states\n",
        composed.frames.size(), composed.frames_with_names, composed.refine_frames,
        composed.unfinished, direct.frames.size(), direct.frames_with_names, direct.refine_frames,
        direct.unfinished);
    CHECK(composed.unfinished == 0);
    CHECK(composed.refine_frames > 1 && composed.names_across_rows > 0);
    CHECK(direct.unfinished > 0); // the hook can see an unfinished picture
    // Off-screen drawing changes how a picture arrives, not one pixel of it.
    CHECK(composed.frames.size() == direct.frames.size());
    for (std::size_t i = 0; i < std::min(composed.frames.size(), direct.frames.size()); ++i)
        if (composed.frames[i] != direct.frames[i]) {
            std::printf("step %zu (%s) ends in different pixels\n", i, composed.names[i]);
            CHECK(false);
        }
    refusal(display, *scene, packs);
    XCloseDisplay(watch.reader);
    XCloseDisplay(display);
    return TEST_MAIN_RESULT();
}
