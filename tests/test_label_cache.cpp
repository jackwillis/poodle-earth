// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// When native labels may be drawn, and when their cached placement must be redone (#256).
#include "check.hpp"
#include "globe/app.hpp"
#include "globe/label_cache.hpp"
#include "globe/shown_frame.hpp"
#include <array>
using namespace globe;

namespace {

// Ticks until the settle and refine delays have passed and refinement has started.
void settle(Model& m, std::uint64_t& t) {
    for (int i = 0; i < 8 && m.stage != QualityStage::Refine; ++i) {
        t += 400;
        (void)update(m, Tick{t});
    }
}

// A model with two terrain levels registered and zoomed in until both are wanted, so the first
// refinement job is not the last.
Model two_level_model(std::uint64_t& t) {
    Model m = initial_model(400, 300);
    (void)update(m, RegisterElevation{0, 360, 180});
    (void)update(m, RegisterElevation{1, 720, 360});
    for (int i = 0; i < 8 && m.camera.radius_px < 600; ++i)
        (void)update(m, Wheel{t, 1});
    settle(m, t);
    return m;
}

} // namespace

int main() {
    // labels_ready: from the first Refine frame, before refinement finishes; never while moving,
    // settling or held by a drag.
    {
        Model m = initial_model(400, 300);
        CHECK(m.stage != QualityStage::Refine && !labels_ready(m));
        std::uint64_t t = 0;
        m = two_level_model(t);
        CHECK(m.stage == QualityStage::Refine);
        CHECK(m.refine_active && m.refine_level != m.refine_target); // the coarse level runs
        CHECK(labels_ready(m));
        CHECK(!frame_settled(m, true)); // overlays, hover and the bar still wait
        CHECK(labels_ready(m) && !frame_settled(m, false));

        // A drag moves the view: no labels while it is held, settling, or before refining.
        (void)update(m, PointerDown{t, 200, 150});
        CHECK(labels_ready(m)); // a press alone changes nothing
        (void)update(m, PointerMove{t + 10, 230, 150});
        CHECK(m.drag_active && presentation_held(m) && !labels_ready(m));
        (void)update(m, PointerUp{t + 20});
        t += 20;
        CHECK(m.stage == QualityStage::Moving && !labels_ready(m));
        t += kSettleDelayMs;
        (void)update(m, Tick{t});
        CHECK(m.stage == QualityStage::Settle && !labels_ready(m)); // not at Settle (owner)
        settle(m, t);
        CHECK(m.stage == QualityStage::Refine && labels_ready(m));

        // A drag that pauses long enough starts refining while held: still no labels until
        // release, then at once, with no view change.
        (void)update(m, PointerDown{t, 200, 150});
        (void)update(m, PointerMove{t + 10, 240, 150});
        t += 10 + kDragPauseMs;
        (void)update(m, Tick{t});
        t += kRefineDelayMs;
        (void)update(m, Tick{t});
        CHECK(m.stage == QualityStage::Refine && presentation_held(m) && !labels_ready(m));
        const auto generation = m.generation;
        (void)update(m, PointerUp{t + 1});
        CHECK(m.generation == generation && labels_ready(m));
    }

    // The placement key: a camera, size, data or style change invalidates; presentation-only
    // messages (Expose is Repaint), preferences, picks and refinement steps do not.
    {
        std::uint64_t t = 0;
        Model m = two_level_model(t);
        const auto key = label_placement_key(m, true, true, 1);
        LabelPlacement placement;
        CHECK(!placement.valid_for(key)); // nothing placed yet
        placement.key = key;
        placement.countries = 3;
        CHECK(placement.valid_for(key));

        const auto same = [&](const Msg& msg) {
            Model copy = m;
            (void)update(copy, msg);
            return placement.valid_for(label_placement_key(copy, true, true, 1));
        };
        CHECK(same(Repaint{}));
        Preferences prefs = m.prefs;
        prefs.units = prefs.units == Units::Metric ? Units::Imperial : Units::Metric;
        CHECK(same(SetPreferences{prefs}));
        CHECK(same(PickResolved{Selection{Selection::Kind::Country, 4}}));
        CHECK(same(RefinementFinished{m.generation, m.refine_level})); // the next level starts
        CHECK(same(PointerDown{t, 10, 10}));                           // a press alone

        CHECK(!same(CommandIssued{t, Command::Left}));
        CHECK(!same(CommandIssued{t, Command::ZoomIn}));
        CHECK(!same(Wheel{t, 1}));
        CHECK(!same(Resize{500, 300}));
        CHECK(!same(RegisterElevation{1, 1440, 720}));

        // The front end's own inputs: which name sets are on and the label faces.
        CHECK(!placement.valid_for(label_placement_key(m, false, true, 1)));
        CHECK(!placement.valid_for(label_placement_key(m, true, false, 1)));
        CHECK(!placement.valid_for(label_placement_key(m, true, true, 2)));

        placement.clear();
        CHECK(!placement.valid_for(key) && placement.countries == 0);
    }

    // shown_label_sets (drag-names experiment): country names on every frame, moving or held;
    // city names only once labels_ready. A set the user turned off never shows.
    {
        Model m = initial_model(400, 300);
        CHECK(m.stage != QualityStage::Refine);
        CHECK((shown_label_sets(m, true, true) == LabelSets{true, false}));
        CHECK((shown_label_sets(m, false, true) == LabelSets{false, false}));
        CHECK(!shown_label_sets(m, false, true).any());
        std::uint64_t t = 0;
        m = two_level_model(t);
        CHECK((shown_label_sets(m, true, true) == LabelSets{true, true}));
        CHECK((shown_label_sets(m, false, true) == LabelSets{false, true}));
        CHECK((shown_label_sets(m, true, false) == LabelSets{true, false}));

        // A drag: countries alone while held, then (released) through Moving and Settle.
        (void)update(m, PointerDown{t, 200, 150});
        (void)update(m, PointerMove{t + 10, 230, 150});
        CHECK(m.stage == QualityStage::Moving && presentation_held(m));
        CHECK((shown_label_sets(m, true, true) == LabelSets{true, false}));
        (void)update(m, PointerUp{t + 20});
        t += 20 + kSettleDelayMs;
        (void)update(m, Tick{t});
        CHECK(m.stage == QualityStage::Settle);
        CHECK((shown_label_sets(m, true, true) == LabelSets{true, false}));
        settle(m, t);
        CHECK((shown_label_sets(m, true, true) == LabelSets{true, true}));

        // A held drag that has paused into Refine still shows countries alone.
        (void)update(m, PointerDown{t, 200, 150});
        (void)update(m, PointerMove{t + 10, 240, 150});
        t += 10 + kDragPauseMs;
        (void)update(m, Tick{t});
        t += kRefineDelayMs;
        (void)update(m, Tick{t});
        CHECK(m.stage == QualityStage::Refine && presentation_held(m));
        CHECK((shown_label_sets(m, true, true) == LabelSets{true, false}));

        // Keyed by the shown sets, the moving placement is not reused once cities join on
        // release, even though the release changes no generation.
        const auto held = shown_label_sets(m, true, true);
        const auto moving_key = label_placement_key(m, held.countries, held.cities, 1);
        const auto generation = m.generation;
        (void)update(m, PointerUp{t + 1});
        CHECK(m.generation == generation);
        const auto released = shown_label_sets(m, true, true);
        LabelPlacement placement;
        placement.key = moving_key;
        CHECK(!placement.valid_for(label_placement_key(m, released.countries, released.cities, 1)));
        // With city names off the two placements are the same, and the moving one is reused.
        const auto off_moving = LabelSets{true, false};
        placement.key = label_placement_key(m, off_moving.countries, off_moving.cities, 1);
        const auto off_released = shown_label_sets(m, true, false);
        CHECK(placement.valid_for(
            label_placement_key(m, off_released.countries, off_released.cities, 1)));
    }

    // Which labels a copy of some rows covers: half-open on both sides.
    {
        const LabelBox box{10, 20, 50, 32};
        CHECK(label_meets_rows(box, 0, 21));
        CHECK(!label_meets_rows(box, 0, 20));
        CHECK(label_meets_rows(box, 31, 40));
        CHECK(!label_meets_rows(box, 32, 40));
        CHECK(label_meets_rows(box, 24, 26));                   // inside
        CHECK(label_meets_rows(box, 0, 300));                   // the whole frame
        CHECK(!label_meets_rows(box, 25, 25));                  // no rows
        CHECK(!label_meets_rows(LabelBox{0, 5, 10, 5}, 0, 10)); // an empty box
    }

    // Labels placed from a filtered batch point at the full list afterwards.
    {
        const std::array<LabelCandidate, 2> batch{
            LabelCandidate{{0, 0, 1}, "Lima", LabelRole::point, 0, LabelSide::right, 0, 17},
            LabelCandidate{{0, 0, 1}, "Quito", LabelRole::point, 0, LabelSide::right, 0, 4}};
        std::array<PlacedLabel, 2> placed{};
        placed[0].candidate = 1;
        placed[1].candidate = 0;
        rebase_placed_labels(batch, placed);
        CHECK(placed[0].candidate == 4 && placed[1].candidate == 17);
    }
    return TEST_MAIN_RESULT();
}
