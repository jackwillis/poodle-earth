// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// Where a replayed trace should leave the program, on any front end (#381):
//
//   replay_outcome TRACE WIDTH HEIGHT
//
// Replays TRACE on a clock of its own with the real update(), TraceReplay, catalogs and picking,
// but with no window, no drawing and refinement that finishes at once. Prints one JSON line for
// each wait, with the state as model_state.hpp writes it and the name of what is selected.
//
// A front end that agrees passed on every input, did every pick and has the same catalogs, and its
// arithmetic came out the same. It shares update() with this program, so agreement does not show
// that update() is right, and it says nothing about pixels. Traces with double clicks do not belong
// here: a slow machine may replay the second press too late.
#include "globe/app.hpp"
#include "globe/countries.hpp"
#include "globe/elevation.hpp"
#include "globe/embedded_countries.hpp"
#include "globe/embedded_elevation.hpp"
#include "globe/embedded_places.hpp"
#include "globe/overlays.hpp"
#include "globe/places.hpp"
#include "model_state.hpp"
#include "trace_replay.hpp"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
using namespace globe;
namespace {
struct Outcome {
    Model model;
    Overlays overlays;
    std::uint64_t now = 1000, wake = 0;

    void apply(const Msg& msg) {
        const Effects fx = update(model, msg);
        if (fx.wake_after_ms != 0)
            wake = now + fx.wake_after_ms;
        if (fx.pick) {
            const auto picked = overlays.click(model.camera, fx.pick_at, model.selection).picked;
            if (picked)
                apply(PickResolved{*picked});
        }
        if (fx.refine)
            apply(RefinementFinished{fx.refine->generation, fx.refine->level});
    }
    bool settled() const {
        return replay_settled(model, {.foreground = true}); // nothing is ever owed to a screen
    }
};
} // namespace
int main(int argc, char** argv) {
    const int width = argc == 4 ? std::atoi(argv[2]) : 0;
    const int height = argc == 4 ? std::atoi(argv[3]) : 0;
    if (width < 1 || height < 1 || width > kMaxViewportDimension ||
        height > kMaxViewportDimension) {
        std::fprintf(stderr, "usage: replay_outcome TRACE WIDTH HEIGHT\n");
        return 2;
    }
    std::ifstream in(argv[1], std::ios::binary);
    std::string text{std::istreambuf_iterator<char>(in), {}};
    text.resize(normalize_line_ends(text.data(), text.size()));
    TraceReplay replay;
    const ReplayCheck check = replay.load(text);
    const auto countries = Countries::parse(kEmbeddedCountriesData, kEmbeddedCountriesSize);
    const auto places = Places::parse(kEmbeddedPlacesData, kEmbeddedPlacesSize);
    const auto grid = Elevation::parse(kEmbeddedElevationData, kEmbeddedElevationSize);
    if (check.status != ReplayStatus::Ready || !countries || !places || !grid) {
        std::fprintf(stderr, "replay_outcome: %s: %s at line %zu\n", argv[1],
                     replay_status_name(check.status), check.line);
        return 2;
    }
    const auto country_scene = CountryScene::create(*countries);
    const auto place_scene = PlaceScene::create(*places);
    if (!country_scene || !place_scene)
        return 2;
    Outcome o{initial_model(width, height), {}};
    o.overlays.attach(&*countries, &*country_scene, &*places, &*place_scene);
    o.apply(RegisterElevation{0, grid->width(), grid->height()});
    o.apply(Tick{o.now});
    while (replay.active()) {
        const auto step = replay.poll(o.now, replay.waiting() && o.settled());
        if (step.msg)
            o.apply(*step.msg);
        if (step.wait) {
            const Selection chosen = o.model.selection;
            std::string_view name;
            if (chosen.kind == Selection::Kind::Country && chosen.index < countries->count())
                name = countries->name(chosen.index);
            else if (chosen.kind == Selection::Kind::Place && chosen.index < places->count())
                name = places->name(chosen.index);
            const ModelState state(o.model);
            std::printf("{\"wait\":%u,\"settled\":%s,\"state\":\"%.*s\",\"name\":\"%.*s\"}\n",
                        static_cast<unsigned>(step.wait->number),
                        step.wait->settled ? "true" : "false",
                        static_cast<int>(state.text().size()), state.text().data(),
                        static_cast<int>(name.size()), name.data());
        }
        ++o.now;
        if (o.wake != 0 && o.now >= o.wake) {
            o.wake = 0;
            o.apply(Tick{o.now});
        }
    }
    return replay.outcome() == ReplayOutcome::Completed ? 0 : 1;
}
