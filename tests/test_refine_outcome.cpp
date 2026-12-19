// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// Refinement completion versus abort (#268): a job that gives up must not advance the model or
// record a settled view. Drives the real RefinementJob and RefineRunner, and delivers outcomes the
// way both front ends do: RefinementFinished only for a finished outcome, from its own identity.
#include "atlas_util.hpp"
#include "check.hpp"
#include "globe/app.hpp"
#include "globe/refine_runner.hpp"
#include "globe/render.hpp"
#include "globe/shown_frame.hpp"
#include "globe/terrain.hpp"
#include <cstdio>
#include <optional>
#include <vector>
using namespace globe;
namespace {
std::vector<std::uint8_t> read_file(const char* path) {
    std::vector<std::uint8_t> raw;
    std::FILE* file = std::fopen(path, "rb");
    if (file == nullptr)
        return raw;
    int c;
    while ((c = std::fgetc(file)) != EOF)
        raw.push_back(static_cast<std::uint8_t>(c));
    std::fclose(file);
    return raw;
}
bool same_view(const Camera& a, const Camera& b) {
    return a.forward.x == b.forward.x && a.forward.y == b.forward.y && a.forward.z == b.forward.z &&
           a.up.x == b.up.x && a.up.y == b.up.y && a.up.z == b.up.z && a.radius_px == b.radius_px;
}

// A job's end is Running, then Finished or Aborted, whatever stops it.
void test_job_end(const Scene& scene, TerrainScene& terrain) {
    auto fb = Framebuffer::create(64, 48);
    auto wider = Framebuffer::create(65, 48);
    CHECK(fb && wider);
    if (!fb || !wider)
        return;
    const Model m = initial_model(64, 48);
    const auto make = [&](TerrainScene* t) {
        auto quality = quality_for(m);
        quality.terrain = t != nullptr; // the job claims the terrain workspace only for terrain
        return RefinementJob(m.camera, scene, kDefaultPalette, effective_layers(m), quality, 7, t);
    };
    {
        auto job = make(nullptr);
        CHECK(job.end() == JobEnd::Running && job.generation() == 7);
        while (job.active())
            job.step(*fb, 7, 4096);
        CHECK(job.end() == JobEnd::Finished);
        job.cancel(); // a cancel after the end does not rewrite it
        CHECK(job.end() == JobEnd::Finished);
        job.step(*fb, 8, 4096); // nor does a later mismatched step
        CHECK(job.end() == JobEnd::Finished);
    }
    {
        auto job = make(nullptr);
        job.step(*fb, 7, 1);
        job.cancel();
        CHECK(!job.active() && job.end() == JobEnd::Aborted);
    }
    {
        auto job = make(nullptr);
        job.step(*fb, 7, 1);
        job.step(*fb, 8, 1); // generation mismatch
        CHECK(!job.active() && job.end() == JobEnd::Aborted);
    }
    {
        auto job = make(nullptr);
        job.step(*fb, 7, 1);
        job.step(*wider, 7, 1); // framebuffer-size mismatch
        CHECK(!job.active() && job.end() == JobEnd::Aborted);
    }
    {
        auto job = make(&terrain);
        job.step(*fb, 7, 1);
        terrain.claim(); // another job took the terrain workspace
        job.step(*fb, 7, 1);
        CHECK(!job.active() && job.end() == JobEnd::Aborted);
    }
}

// The runner reports each job's end once, stamped with the job's identity, not the model's.
void test_take_outcome(const Scene& scene) {
    auto fb = Framebuffer::create(64, 48);
    CHECK(fb.has_value());
    if (!fb)
        return;
    Model m = initial_model(64, 48);
    RefineRunner runner(scene);
    CHECK(!runner.take_outcome() && !runner.unfinished()); // no job
    m.generation = 41;
    m.refine_level = 2;
    runner.start(m, &*fb, nullptr);
    runner.step(*fb, m, 1);
    CHECK(runner.active() && !runner.take_outcome() && runner.unfinished()); // still running
    const double reached = runner.job()->progress();
    CHECK(reached < 1.0);
    m.generation = 42; // the model moved on; the job did not
    m.refine_level = 3;
    runner.step(*fb, m); // the generation mismatch aborts the job
    const auto aborted = runner.take_outcome();
    CHECK(aborted && !aborted->finished() && aborted->end == JobEnd::Aborted);
    CHECK(aborted && aborted->generation == 41 && aborted->level == 2);
    // #314: an aborted job stays unfinished and keeps the progress it reached.
    CHECK(runner.unfinished() && runner.job()->progress() == reached);
    CHECK(!runner.take_outcome()); // reported once
    runner.start(m, &*fb, nullptr);
    while (runner.active())
        runner.step(*fb, m, 4096);
    const auto done = runner.take_outcome();
    CHECK(done && done->finished() && done->generation == 42 && done->level == 3);
    CHECK(!runner.unfinished() && runner.job()->progress() == 1.0);
    CHECK(!runner.take_outcome());
    runner.cancel(&*fb, m.camera); // cancelling a finished job reports nothing new
    CHECK(!runner.take_outcome());
}

// stalled() needs all of: an abort, a model waiting for a job, and that job's generation and level.
void test_stalled() {
    Model m = initial_model(64, 48);
    m.generation = 9;
    m.refine_level = 1;
    m.refine_active = true;
    const RefineOutcome aborted{JobEnd::Aborted, 9, 1};
    const RefineOutcome finished{JobEnd::Finished, 9, 1};
    const RefineOutcome running{JobEnd::Running, 9, 1};
    const RefineOutcome older{JobEnd::Aborted, 8, 1}; // an older job
    const RefineOutcome other{JobEnd::Aborted, 9, 0}; // another level
    CHECK(aborted.stalled(m));
    CHECK(!finished.stalled(m));
    CHECK(!running.stalled(m));
    CHECK(!older.stalled(m));
    CHECK(!other.stalled(m));
    m.refine_active = false;
    CHECK(!aborted.stalled(m)); // the model is not waiting
}

struct Packs {
    TerrainScene* level0;
    TerrainScene* level1;
    TerrainScene* for_model(const Model& m) const {
        return quality_for(m).elevation_level == 1 ? level1 : level0;
    }
};
enum class Fault { None, TerrainToken, FramebufferSize, Cancel };
struct Delivery {
    unsigned finished = 0, aborted = 0, stalled = 0;
};
// Runs the runner as the front ends do until it stops without a successor. `fault` is injected
// `after` steps into the job at `fault_level`.
Delivery drive(Model& m, RefineRunner& runner, Framebuffer& fb, Framebuffer& wrong,
               const Packs& packs, Fault fault = Fault::None, unsigned fault_level = 0,
               unsigned after = 3) {
    Delivery d;
    unsigned steps = 0;
    bool injected = false;
    while (runner.active()) {
        Framebuffer* target = &fb;
        if (!injected && fault != Fault::None && m.refine_level == fault_level && steps == after) {
            injected = true;
            if (fault == Fault::TerrainToken)
                packs.for_model(m)->claim();
            else if (fault == Fault::FramebufferSize)
                target = &wrong;
            else
                runner.cancel(&fb, m.camera);
        }
        if (runner.active())
            runner.step(*target, m, 4096);
        ++steps;
        if (const auto outcome = runner.take_outcome()) {
            if (!outcome->finished()) {
                ++d.aborted;
                d.stalled += outcome->stalled(m) ? 1U : 0U;
                break;
            }
            ++d.finished;
            steps = 0;
            const auto fx = update(m, RefinementFinished{outcome->generation, outcome->level});
            if (fx.refine)
                runner.start(m, &fb, packs.for_model(m));
        }
    }
    return d;
}
void settle_and_start(Model& m, RefineRunner& runner, Framebuffer& fb, const Packs& packs,
                      std::uint64_t at) {
    update(m, Tick{at + 250});
    const auto fx = update(m, Tick{at + 251});
    CHECK(fx.refine.has_value());
    if (fx.refine)
        runner.start(m, &fb, packs.for_model(m));
}

// Two levels (1 and 0.5 degree) at a radius that targets the finer one.
void test_model_outcomes(const Scene& scene, TerrainScene& coarse, TerrainScene& fine) {
    auto fb = Framebuffer::create(640, 480);
    auto wrong = Framebuffer::create(641, 480);
    CHECK(fb && wrong);
    if (!fb || !wrong)
        return;
    const Packs packs{&coarse, &fine};
    const auto fresh = [] {
        Model m = initial_model(640, 480);
        update(m, RegisterElevation{0, 360, 180});
        update(m, RegisterElevation{1, 720, 360});
        for (unsigned k = 0; k < 20; ++k)
            update(m, Wheel{100 + k, 1});
        return m;
    };

    // Successful final publication: both levels finish and the view settles.
    {
        Model m = fresh();
        RefineRunner runner(scene);
        settle_and_start(m, runner, *fb, packs, 200);
        CHECK(m.refine_target == 1 && m.refine_level == 0);
        const auto d = drive(m, runner, *fb, *wrong, packs);
        CHECK(d.finished == 2 && d.aborted == 0);
        CHECK(!m.refine_active && m.has_settled && same_view(m.settled_camera, m.camera));
        CHECK(!runner.unfinished() && frame_settled(m, runner.unfinished()));
        CHECK(bar_progress(m, runner.job()) == -1.0);
    }

    // An abort at the coarse level, by each cause, does not advance the level, start a successor
    // or settle; a later valid event refines again and settles, with no automatic retry between.
    for (const auto fault : {Fault::TerrainToken, Fault::FramebufferSize, Fault::Cancel}) {
        Model m = fresh();
        RefineRunner runner(scene);
        settle_and_start(m, runner, *fb, packs, 200);
        const auto d = drive(m, runner, *fb, *wrong, packs, fault, 0);
        CHECK(d.finished == 0 && d.aborted == 1);
        CHECK(d.stalled == 1); // no input changed the view: the model still waits for this job
        CHECK(m.refine_active && m.refine_level == 0 && !m.has_settled);
        CHECK(!runner.active() && !runner.take_outcome()); // nothing restarted it
        // #314: the bar shows where the coarse level stopped, not the level as complete.
        const double bar = bar_progress(m, runner.job());
        CHECK(bar >= 0.0 && bar < 0.5);
        CHECK(runner.unfinished() && !frame_settled(m, runner.unfinished()));
        update(m, Wheel{5000, 1});
        settle_and_start(m, runner, *fb, packs, 5000);
        const auto again = drive(m, runner, *fb, *wrong, packs);
        CHECK(again.finished == 2 && again.aborted == 0);
        CHECK(!m.refine_active && m.has_settled && same_view(m.settled_camera, m.camera));
    }

    // An abort that input caused is not stalled: the generation moved on before the outcome is
    // read.
    {
        Model m = fresh();
        RefineRunner runner(scene);
        settle_and_start(m, runner, *fb, packs, 200);
        runner.step(*fb, m, 1);
        const auto before = m.generation;
        update(m, Wheel{8000, 1}); // the front ends cancel the runner after a generation change
        CHECK(m.generation != before);
        runner.cancel(&*fb, m.camera);
        const auto outcome = runner.take_outcome();
        CHECK(outcome && outcome->end == JobEnd::Aborted && !outcome->stalled(m));
    }

    // An abort at the final level keeps the earlier settled view rather than recording this one.
    {
        Model m = fresh();
        RefineRunner runner(scene);
        settle_and_start(m, runner, *fb, packs, 200);
        drive(m, runner, *fb, *wrong, packs);
        CHECK(m.has_settled);
        const Camera settled = m.settled_camera;
        update(m, Wheel{6000, 1});
        CHECK(!same_view(m.camera, settled));
        settle_and_start(m, runner, *fb, packs, 6000);
        // Only the radius changed, so refinement may resume straight at the final level.
        const auto d = drive(m, runner, *fb, *wrong, packs, Fault::TerrainToken, 1);
        CHECK(d.aborted == 1);
        CHECK(m.refine_active && m.refine_level == 1);
        CHECK(m.has_settled && same_view(m.settled_camera, settled));
        // #314: at the final level an inactive job used to read as settled; an aborted one does
        // not, and the bar stays up at the level's progress.
        CHECK(m.stage == QualityStage::Refine && m.refine_level == m.refine_target);
        CHECK(frame_settled(m, runner.active())); // the old reading
        CHECK(!frame_settled(m, runner.unfinished()));
        const double bar = bar_progress(m, runner.job());
        CHECK(bar >= 0.0 && bar < 1.0);
    }

    // Stale outcomes: one from a job whose generation the model has left, and a duplicate of an
    // outcome the model already took, are both ignored.
    {
        Model m = fresh();
        RefineRunner runner(scene);
        settle_and_start(m, runner, *fb, packs, 200);
        while (runner.active())
            runner.step(*fb, m, 4096);
        const auto old = runner.take_outcome();
        CHECK(old && old->finished() && old->level == 0);
        if (!old)
            return;
        update(m, Wheel{7000, 1});
        settle_and_start(m, runner, *fb, packs, 7000);
        CHECK(m.generation != old->generation);
        const auto level = m.refine_level;
        auto fx = update(m, RefinementFinished{old->generation, old->level});
        CHECK(!fx.refine && m.refine_active && m.refine_level == level && runner.active());
        while (runner.active())
            runner.step(*fb, m, 4096);
        const auto first = runner.take_outcome();
        CHECK(first && first->finished() && first->level == 0);
        if (!first)
            return;
        fx = update(m, RefinementFinished{first->generation, first->level});
        CHECK(fx.refine && m.refine_level == 1);
        fx = update(m, RefinementFinished{first->generation, first->level}); // duplicate
        CHECK(!fx.refine && m.refine_active && m.refine_level == 1 && !m.has_settled);
    }
}
} // namespace
int main() {
    auto ab =
        atlas_util::make_atlas({{1, {{20000, 20000}, {26000, 24000}, {32000, 20000}}}}, "outcome");
    auto atlas = Atlas::parse(ab.data(), ab.size());
    CHECK(atlas.has_value());
    if (!atlas)
        return TEST_MAIN_RESULT();
    auto scene = Scene::create(*atlas);
    const auto raw0 = read_file("data/elevation-1deg.gelv");
    const auto raw1 = read_file("data/elevation-0.5deg.gelv");
    auto grid0 = Elevation::parse(raw0.data(), raw0.size());
    auto grid1 = Elevation::parse(raw1.data(), raw1.size());
    CHECK(scene && grid0 && grid1);
    if (!scene || !grid0 || !grid1)
        return TEST_MAIN_RESULT();
    auto coarse = TerrainScene::create(*grid0);
    auto fine = TerrainScene::create(*grid1);
    CHECK(coarse && fine);
    if (!coarse || !fine)
        return TEST_MAIN_RESULT();
    test_job_end(*scene, *coarse);
    test_take_outcome(*scene);
    test_stalled();
    test_model_outcomes(*scene, *coarse, *fine);
    return TEST_MAIN_RESULT();
}
