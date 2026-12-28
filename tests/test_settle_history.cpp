// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// The settled globe depends on the view and its settings only: not on how the refinement was cut
// into steps, nor on what was on screen before (a zoom preview, another look, a job cancelled
// part-way). Each session's settled frame is compared with one rendered with nothing before it.
#include "check.hpp"
#include "elevation_packs.hpp"
#include "globe/embedded_atlas.hpp"
#include "globe/embedded_elevation.hpp"
#include "globe/embedded_places.hpp"
#include "globe/refine_runner.hpp"
#include <cstdint>
#include <cstring>
#include <random>
using namespace globe;
namespace {
constexpr int kW = 240, kH = 180;
enum class Steps : std::uint8_t { usual, single, whole, mixed };
struct Session {
    ElevationPacks packs;
    Model model = initial_model(kW, kH);
    std::optional<Framebuffer> fb = Framebuffer::create(kW, kH);
    RefineRunner runner;
    std::mt19937 random{7};
    std::uint64_t time = 1000;
    Steps steps;
    Session(const Scene& scene, const PlaceScene& places, Steps how) : runner(scene), steps(how) {
        CHECK(fb.has_value());
        CHECK(packs.initialize(kEmbeddedElevationData, kEmbeddedElevationSize));
        packs.register_levels(model);
        runner.set_places(&places);
        runner.render_moving(*fb, model, packs.for_model(model));
    }
    unsigned budget() {
        switch (steps) {
        case Steps::usual:
            return 64;
        case Steps::single:
            return 1;
        case Steps::whole:
            return 5000;
        case Steps::mixed:
            return 1 + static_cast<unsigned>(random() % 300);
        }
        return 64;
    }
    // What both front ends do around update().
    void apply(const Msg& msg) {
        const auto generation = model.generation;
        const auto stage = model.stage;
        auto fx = update(model, msg);
        if (generation != model.generation) {
            runner.cancel(&*fb, model.camera);
            fx.redraw |= stage == QualityStage::Refine;
        }
        if (fx.refine)
            CHECK(runner.start(model, &*fb, packs.for_model(model)));
        if (fx.redraw)
            runner.render_moving(*fb, model, packs.for_model(model));
    }
    void command(Command c) { apply(CommandIssued{time += 10, c}); }
    // Runs until settled, or for `limit` steps of refinement.
    void settle(int limit = -1) {
        for (;;) {
            if (runner.active()) {
                if (limit-- == 0)
                    return;
                runner.step(*fb, model, budget());
                const auto outcome = runner.take_outcome();
                if (outcome && outcome->finished())
                    apply(RefinementFinished{outcome->generation, outcome->level});
            } else if (model.stage == QualityStage::Refine) {
                CHECK(!model.refine_active);
                return;
            } else {
                apply(Tick{time += 60});
            }
        }
    }
};
} // namespace
int main() {
    const auto atlas = Atlas::parse(kEmbeddedAtlasData, kEmbeddedAtlasSize);
    const auto scene = atlas ? Scene::create(*atlas) : std::nullopt;
    const auto places = Places::parse(kEmbeddedPlacesData, kEmbeddedPlacesSize);
    const auto marks = places ? PlaceScene::create(*places) : std::nullopt;
    CHECK(scene && marks);
    if (!scene || !marks)
        return TEST_MAIN_RESULT();
    int compared = 0, interrupted = 0;
    for (const Steps steps : {Steps::usual, Steps::single, Steps::whole, Steps::mixed}) {
        Session session(*scene, *marks, steps);
        std::mt19937 random{99}; // the same journey for every way of stepping
        for (int i = 0; i < 40; ++i) {
            session.settle(random() % 3 != 0 ? -1 : static_cast<int>(random() % 200));
            interrupted += session.runner.active() ? 1 : 0;
            switch (random() % 7) {
            case 0:
                session.command(Command::ToggleBorders);
                break;
            case 1:
                session.command(Command::ToggleGraticule);
                break;
            case 2:
                session.command(Command::CycleStyle);
                break;
            case 3:
                session.command(Command::Left);
                break;
            case 4:
            case 5:
                session.apply(Wheel{session.time += 10, static_cast<int>(random() % 7) - 3});
                break;
            case 6:
                session.apply(FindChosen{session.time += 10,
                                         {Selection::Kind::Place, 3},
                                         {static_cast<double>(random() % 120) - 60,
                                          static_cast<double>(random() % 360) - 180}});
                break;
            }
            if (random() % 2 != 0)
                continue;
            session.settle();
            Session fresh(*scene, *marks, Steps::usual);
            fresh.model.camera = session.model.camera;
            fresh.model.layers = session.model.layers;
            fresh.model.terrain_style = session.model.terrain_style;
            fresh.settle();
            CHECK(std::memcmp(fresh.fb->data(), session.fb->data(), fresh.fb->byte_size()) == 0);
            ++compared;
        }
    }
    CHECK(compared > 40 && interrupted > 10);
    return TEST_MAIN_RESULT();
}
