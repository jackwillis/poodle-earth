// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// A refinement whose elevation pack does not have the registered dimensions is refused (#266).
// Drives the real X11 adapter in-process (like test_x11_approved_repaint): apply() starts the job,
// refine_step() polls it. The mismatch is injected by registering level 0 at a size the embedded
// pack does not have, the only way to reach it: X11 registers its levels from the same store that
// supplies them. Checks that the adapter counts the refusal, sends no RefinementFinished, leaves
// the frame unsettled, and refines normally once the registration is corrected.
//
// The private members are opened with a test-only `#define private public` after every standard and
// X11 header is already included; no production source or header is changed.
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

constexpr int kW = 200, kH = 150;

void drain(App& app) {
    XSync(app.dpy_, False);
    while (XPending(app.dpy_) > 0) {
        XEvent ev{};
        XNextEvent(app.dpy_, &ev);
        app.handle(ev);
    }
}

// Advances model time until a refinement has been started (or the model stops asking for one).
bool tick_to_refine(App& app, std::uint64_t& now) {
    const auto jobs = app.refinement_jobs_;
    for (int i = 0; i < 100 && app.refinement_jobs_ == jobs; ++i) {
        now += 50;
        app.apply(Tick{now});
    }
    return app.refinement_jobs_ != jobs;
}

struct Snapshot {
    QualityStage stage;
    bool refine_active;
    unsigned refine_level;
    std::uint64_t generation;
    bool operator==(const Snapshot&) const = default;
};
Snapshot snapshot(const Model& m) {
    return {m.stage, m.refine_active, m.refine_level, m.generation};
}

void run(Display* display, const Scene& scene, ElevationPacks& packs) {
    Options options;
    options.width = kW;
    options.height = kH;
    App app(display, scene, packs, options);
    CHECK(app.init());
    drain(app);
    const auto pack = app.model_.elevations[0];
    CHECK(pack.width != 0 && pack.width == 2 * pack.height);
    std::uint64_t now = monotonic_ns() / 1000000ULL + 1000;

    // Refused: level 0 registered at twice the size of the pack X11 will supply for it.
    app.apply(RegisterElevation{0, 2 * pack.width, 2 * pack.height});
    const bool started = tick_to_refine(app, now);
    CHECK(started);
    if (!started)
        return;
    CHECK(app.terrain_refusals_ == 1);
    CHECK(app.model_.stage == QualityStage::Refine);
    CHECK(!app.runner_.active() && app.runner_.unfinished());
    CHECK(!frame_settled(app.model_, app.runner_.unfinished()));
    // The adapter's poll does nothing with the refused job: no RefinementFinished, no new job.
    const auto before = snapshot(app.model_);
    const auto jobs = app.refinement_jobs_;
    for (int i = 0; i < 8; ++i) {
        app.refine_step();
        now += 50;
        app.apply(Tick{now});
    }
    CHECK(snapshot(app.model_) == before);
    CHECK(app.refinement_jobs_ == jobs);
    // The outcome is still there to read, and says why.
    const auto outcome = app.runner_.take_outcome();
    CHECK(outcome && !outcome->finished() && outcome->grid_mismatch);

    // Recovered: the registration matches the pack again, and the next job runs to the end.
    app.apply(RegisterElevation{0, pack.width, pack.height});
    const bool restarted = tick_to_refine(app, now);
    CHECK(restarted);
    if (!restarted)
        return;
    CHECK(app.runner_.active());
    for (int i = 0; i < 100000 && app.runner_.active(); ++i)
        app.refine_step();
    CHECK(!app.runner_.unfinished());
    CHECK(app.terrain_refusals_ == 1); // the matching job was not counted
}

// Control: with the registration X11 made itself, nothing is refused.
void control(Display* display, const Scene& scene, ElevationPacks& packs) {
    Options options;
    options.width = kW;
    options.height = kH;
    App app(display, scene, packs, options);
    CHECK(app.init());
    drain(app);
    std::uint64_t now = monotonic_ns() / 1000000ULL + 1000;
    CHECK(tick_to_refine(app, now));
    CHECK(app.runner_.active());
    CHECK(app.terrain_refusals_ == 0);
}

} // namespace

int main() {
    auto* display = XOpenDisplay(nullptr);
    if (!display)
        return 2;
    const auto atlas = Atlas::parse(kEmbeddedAtlasData, kEmbeddedAtlasSize);
    const auto scene = atlas ? Scene::create(*atlas) : std::nullopt;
    ElevationPacks packs;
    if (!scene || !packs.initialize(kEmbeddedElevationData, kEmbeddedElevationSize))
        return 2;
    control(display, *scene, packs);
    run(display, *scene, packs);
    XCloseDisplay(display);
    return TEST_MAIN_RESULT();
}
