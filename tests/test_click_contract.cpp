// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// What a reader may expect of clicks, time and Find, checked over generated input. The rules come
// from the user guide and app.hpp's contracts, not from how update() is written:
//   - A plain click picks once, where it was made, after the double-click time. A second press, a
//     change of the view or a Find choice in between withdraws it.
//   - Whatever is still owed (a click, settling) has a wake armed: with no more input, one deadline
//     at a time is enough to finish.
//   - A changed view is rendered, under a new generation.
//   - A Find choice selects the place and puts it at the center.
// Usage: test_click_contract [FIRST_SEED COUNT]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <random>

#include "globe/app.hpp"
#include "globe/trackball.hpp"

using namespace globe;

namespace {

struct Reader {
    std::mt19937_64 random;
    Model model;
    std::uint64_t now = 1000, wake = 0;
    std::optional<RefinementFinished> job;
    bool down = false;
    ScreenPoint pressed{};
    struct Click {
        ScreenPoint at;
        std::uint64_t due;
    };
    std::optional<Click> click; // made and not yet answered
    const char* broken = nullptr;
    int picks = 0;

    explicit Reader(std::uint64_t seed) : random(seed), model(initial_model(320, 240)) {
        for (unsigned level = 0; level < kElevationLevels; ++level)
            if (below(2) == 0)
                send(RegisterElevation{level, 90u << level, 45u << level});
        send(Tick{now});
    }
    int below(int n) { return static_cast<int>(random() % static_cast<std::uint64_t>(n)); }
    void expect(bool ok, const char* rule) {
        if (!ok && !broken)
            broken = rule;
    }
    void send(const Msg& msg) {
        const Camera before = model.camera;
        const auto generation = model.generation;
        const Effects fx = update(model, msg);
        const Camera& after = model.camera;
        const bool moved = length(before.forward - after.forward) != 0.0 ||
                           length(before.up - after.up) != 0.0 ||
                           before.radius_px != after.radius_px || before.width != after.width ||
                           before.height != after.height;
        expect(!moved || (fx.redraw && model.generation != generation),
               "a changed view is rendered under a new generation");
        if (fx.wake_after_ms != 0)
            wake = now + fx.wake_after_ms;
        if (model.generation != generation) {
            job.reset();
            click.reset();
        }
        if (fx.refine)
            job = RefinementFinished{fx.refine->generation, fx.refine->level};
        if (fx.pick) {
            ++picks;
            expect(click.has_value(), "a pick answers a click that still stands");
            if (click) {
                expect(now >= click->due, "a pick waits for the double-click time");
                expect(fx.pick_at.x == click->at.x && fx.pick_at.y == click->at.y,
                       "a pick is where the click was made");
            }
            click.reset();
            send(PickResolved{{Selection::Kind::Country, static_cast<std::uint32_t>(below(9))}});
        }
        expect(model.stage == QualityStage::Refine || wake != 0, "settling has a wake armed");
        expect(!click || wake != 0, "a waiting click has a wake armed");
    }
    void pass(std::uint64_t ms) {
        const auto until = now + ms;
        while (wake != 0 && wake <= until) {
            now = wake;
            wake = 0;
            send(Tick{now});
        }
        now = until;
    }
    ScreenPoint anywhere() {
        return {static_cast<double>(below(model.camera.width)),
                static_cast<double>(below(model.camera.height))};
    }
    void release() {
        const bool plain = model.dragging && !model.drag_active;
        down = false;
        if (plain) // the wake is checked with the click already owed
            click = Click{pressed, now + kPickDelayMs};
        send(PointerUp{now});
    }
    void step() {
        pass(static_cast<std::uint64_t>(below(3) == 0 ? below(600) : below(60)));
        switch (below(14)) {
        case 0:
        case 1:
        case 2:
            if (down)
                break;
            // Often near the last press, so double clicks happen; any press withdraws the click.
            pressed = below(3) == 0 ? pressed : anywhere();
            click.reset();
            send(PointerDown{now, pressed.x, pressed.y});
            down = model.dragging;
            break;
        case 3:
        case 4:
            if (down) {
                const auto to = below(2) == 0 ? anywhere() : pressed;
                send(PointerMove{now, to.x, to.y});
            }
            break;
        case 5:
        case 6:
        case 7:
            if (down)
                release();
            break;
        case 8:
            send(Wheel{now, below(3) - 1});
            break;
        case 9:
            send(CommandIssued{now, static_cast<Command>(below(static_cast<int>(kCommandCount)))});
            break;
        case 10: {
            // Sometimes the place already at the center: then only the selection changes.
            // Within a tenth of a degree of a pole a north-up view stops short, by design.
            const LatLon here = center_of(model.camera);
            const LatLon place = below(3) == 0 && std::fabs(here.lat_deg) < 89.0
                                     ? here
                                     : LatLon{below(170) - 85.0, below(360) - 180.0};
            const Selection chosen{Selection::Kind::Place, static_cast<std::uint32_t>(below(99))};
            click.reset();
            send(FindChosen{now, chosen, place});
            const LatLon center = center_of(model.camera);
            expect(std::fabs(center.lat_deg - place.lat_deg) < 1e-6 &&
                       std::fabs(std::remainder(center.lon_deg - place.lon_deg, 360.0)) < 1e-6,
                   "Find centers the place");
            expect(model.selection == chosen, "Find selects the place");
            break;
        }
        case 11:
            send(Resize{100 + below(500), 100 + below(400)});
            break;
        default:
            if (job) {
                const auto finished = *job;
                job.reset();
                send(finished);
            }
            break;
        }
    }
    void finish() {
        if (down)
            release();
        for (int turn = 0; turn < 100 && (wake != 0 || job); ++turn) {
            if (job) {
                const auto finished = *job;
                job.reset();
                send(finished);
            } else {
                pass(wake > now ? wake - now : 0);
            }
        }
        expect(!click, "every standing click is answered");
        expect(model.stage == QualityStage::Refine && !model.refine_active, "the view settles");
    }
};

} // namespace

int main(int argc, char** argv) {
    const std::uint64_t first = argc > 2 ? std::strtoull(argv[1], nullptr, 10) : 1;
    const std::uint64_t count = argc > 2 ? std::strtoull(argv[2], nullptr, 10) : 1500;
    int failures = 0, picks = 0;
    for (std::uint64_t seed = first; seed < first + count; ++seed) {
        Reader reader(seed);
        for (int i = 0; i < 80 && !reader.broken; ++i)
            reader.step();
        if (!reader.broken)
            reader.finish();
        picks += reader.picks;
        if (reader.broken && failures++ < 5)
            std::printf("seed %llu: broken: %s\n", static_cast<unsigned long long>(seed),
                        reader.broken);
    }
    // Enough clicks must survive to be picked, or the rules above were not exercised.
    const bool exercised = picks > static_cast<int>(count / 2);
    std::printf("click contract: %d of %llu sessions failed, %d picks\n", failures,
                static_cast<unsigned long long>(count), picks);
    return failures != 0 || !exercised;
}
