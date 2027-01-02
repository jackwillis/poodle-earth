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
    // Country labels may follow a held drag. The normal country/city label set remains ready from
    // the first Refine frame after release, before refinement finishes.
    {
        Model m = initial_model(400, 300);
        CHECK(m.stage != QualityStage::Refine && !labels_ready(m));
        CHECK(!country_labels_during_drag(m));
        std::uint64_t t = 0;
        m = two_level_model(t);
        CHECK(m.stage == QualityStage::Refine);
        CHECK(m.refine_active && m.refine_level != m.refine_target); // the coarse level runs
        CHECK(labels_ready(m));
        CHECK(!frame_settled(m, true)); // overlays, hover and the bar still wait
        CHECK(labels_ready(m) && !frame_settled(m, false));

        // Country labels may follow an active drag; the full label set waits for refinement.
        (void)update(m, PointerDown{t, 200, 150});
        CHECK(labels_ready(m)); // a press alone changes nothing
        CHECK(!country_labels_during_drag(m));
        (void)update(m, PointerMove{t + 10, 230, 150});
        CHECK(m.drag_active && presentation_held(m) && !labels_ready(m));
        CHECK(country_labels_during_drag(m));
        (void)update(m, PointerUp{t + 20});
        t += 20;
        CHECK(m.stage == QualityStage::Moving && !labels_ready(m));
        CHECK(!country_labels_during_drag(m));
        t += kSettleDelayMs;
        (void)update(m, Tick{t});
        CHECK(m.stage == QualityStage::Settle && !labels_ready(m)); // not at Settle (owner)
        settle(m, t);
        CHECK(m.stage == QualityStage::Refine && labels_ready(m));

        // A drag that pauses long enough starts refining while held: country labels remain on the
        // held view; all label tiers become ready at release, with no view change.
        (void)update(m, PointerDown{t, 200, 150});
        (void)update(m, PointerMove{t + 10, 240, 150});
        t += 10 + kDragPauseMs;
        (void)update(m, Tick{t});
        t += kRefineDelayMs;
        (void)update(m, Tick{t});
        CHECK(m.stage == QualityStage::Refine && presentation_held(m) && !labels_ready(m));
        CHECK(country_labels_during_drag(m));
        const auto generation = m.generation;
        (void)update(m, PointerUp{t + 1});
        CHECK(m.generation == generation && labels_ready(m));
        CHECK(!country_labels_during_drag(m));
    }

    // #396: country names shown on the last drag frame stay up from release, through the settle
    // delay, until the first Refine frame may draw labels_ready() labels. Before the fix the
    // release repaint wiped them for the settle delay plus the first band (the gap the old rule
    // shows below). A view change after release drops them.
    {
        std::uint64_t t = 0;
        Model m = two_level_model(t);
        ReleasedDragNames released;
        // Whether any rule lets the country names be on screen now.
        const auto names_up = [&](const Model& model) {
            return labels_ready(model) || country_labels_during_drag(model) || released.keep(model);
        };
        const auto old_rule = [](const Model& model) {
            return labels_ready(model) || country_labels_during_drag(model);
        };
        (void)update(m, PointerDown{t, 200, 150});
        (void)update(m, PointerMove{t + 10, 230, 150});
        CHECK(country_labels_during_drag(m) && names_up(m));
        const auto drag_camera = m.camera;
        const auto drag_generation = m.generation;
        t += 20;
        (void)update(m, PointerUp{t});
        released.released(m, true);
        CHECK(m.generation == drag_generation + 1); // a release that moved: one new generation
        CHECK(same_orientation(m.camera, drag_camera) &&
              m.camera.radius_px == drag_camera.radius_px);
        CHECK(!old_rule(m)); // negative control: the old rule shows no names here
        CHECK(released.keep(m) && names_up(m));
        // Wait: the settle delay, then the refine delay.
        t += kSettleDelayMs;
        (void)update(m, Tick{t});
        CHECK(m.stage == QualityStage::Settle && !old_rule(m));
        CHECK(released.keep(m) && names_up(m));
        settle(m, t);
        // The first refined presentation: the released view's own labels take over.
        CHECK(m.stage == QualityStage::Refine && labels_ready(m));
        CHECK(!released.keep(m) && names_up(m));

        // A view change after release drops the kept names: they no longer fit what is shown.
        (void)update(m, PointerDown{t, 200, 150});
        (void)update(m, PointerMove{t + 10, 240, 150});
        t += 20;
        (void)update(m, PointerUp{t});
        released.released(m, true);
        CHECK(released.keep(m));
        (void)update(m, Wheel{t + 5, 1});
        CHECK(!released.keep(m) && !names_up(m));

        // So do a resize, and a drag that showed no names.
        (void)update(m, PointerDown{t + 10, 200, 150});
        (void)update(m, PointerMove{t + 20, 250, 150});
        (void)update(m, PointerUp{t + 30});
        released.released(m, true);
        CHECK(released.keep(m));
        (void)update(m, Resize{420, 300});
        CHECK(!released.keep(m));
        (void)update(m, PointerDown{t + 40, 200, 150});
        (void)update(m, PointerMove{t + 50, 230, 150});
        (void)update(m, PointerUp{t + 60});
        released.released(m, false);
        CHECK(!released.keep(m));

        // A redraw of the same view keeps names that were up, also twice in a row; names that were
        // not up, or were placed for another view, are not brought back.
        {
            std::uint64_t u = 0;
            Model v = two_level_model(u);
            settle(v, u);
            ReleasedDragNames names;
            const auto toggle = [&](Command command, std::optional<std::uint64_t> placed) {
                const auto camera = v.camera;
                const auto generation = v.generation;
                const bool up = names.up(v, placed);
                (void)update(v, CommandIssued{u += 5, command});
                names.redrawn(v, camera, generation, up);
                return up;
            };
            const auto placed = v.generation;
            CHECK(!names.up(v, std::nullopt) && !names.up(v, placed - 1));
            CHECK(toggle(Command::ToggleBorders, placed));
            CHECK(v.generation == placed + 1 && !labels_ready(v) && names.keep(v));
            CHECK(toggle(Command::CycleStyle, placed) && names.keep(v));
            CHECK(!toggle(Command::ToggleDragMode, placed + 1) || names.keep(v)); // nothing redrawn
            CHECK(toggle(Command::Left, placed) && !names.keep(v));
            CHECK(!toggle(Command::ToggleBorders, placed) && !names.keep(v));
        }

        // A new drag takes over from kept names, and drop() forgets them.
        released.released(m, true);
        CHECK(released.keep(m));
        (void)update(m, PointerDown{t + 70, 200, 150});
        (void)update(m, PointerMove{t + 80, 240, 150});
        CHECK(!released.keep(m) && country_labels_during_drag(m));
        released.drop();
        CHECK(!released.keep(m));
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

        // A city's pointer is something country names step aside for (#394).
        CHECK(!same(PickResolved{Selection{Selection::Kind::Place, 4}}));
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

    // The previous frame's country names, for a held drag (#346): only the country part of the
    // placed storage, only when something was placed, and never past the output.
    {
        std::array<PlacedLabel, 4> placed{};
        placed[0].candidate = 7;
        placed[1].candidate = 2;
        placed[2].candidate = 30; // a city, after the countries
        LabelPlacement placement;
        placement.countries = 2;
        placement.large_cities = 1;
        std::array<std::size_t, 4> out{};
        CHECK(previous_country_candidates(placement, placed, out) == 0); // no key: nothing placed
        placement.key = LabelPlacementKey{};
        CHECK(previous_country_candidates(placement, placed, out) == 2);
        CHECK(out[0] == 7 && out[1] == 2 && out[2] == 0);
        CHECK(previous_country_candidates(placement, placed, std::span(out).first(1)) == 1);
        CHECK(previous_country_candidates(placement, std::span(placed).first(1), out) == 1);
        placement.clear();
        CHECK(previous_country_candidates(placement, placed, out) == 0);
    }

    // Drag-label cadence (#346 experiment): select on every frame at 0 or 1; at 4, three drag
    // frames follow the globe and the fourth selects again.
    {
        CHECK(drag_selection_due(0, 0) && drag_selection_due(0, 1) && drag_selection_due(9, 1));
        CHECK(!drag_selection_due(0, 4) && !drag_selection_due(1, 4) && !drag_selection_due(2, 4));
        CHECK(drag_selection_due(3, 4) && drag_selection_due(5, 4));
        const LabelPlacementKey a{1, 640, 480, true, false, 3, std::nullopt};
        LabelPlacementKey b = a;
        b.generation = 2;
        CHECK(same_label_inputs(a, b));
        b.cities = true;
        CHECK(!same_label_inputs(a, b));
        b = a;
        b.width = 641;
        CHECK(!same_label_inputs(a, b));
        b = a;
        b.fonts = 4;
        CHECK(!same_label_inputs(a, b));
        b = a;
        b.pointed = 0; // a city was selected: names must be placed again around its pointer
        CHECK(!same_label_inputs(a, b));
    }
    // The forms a held drag may use (#342): what its last frame showed, or shorter.
    {
        std::array<PlacedLabel, 2> placed{};
        placed[0].candidate = 2;
        placed[0].form = 1;
        placed[1].candidate = 9; // outside the list: ignored
        LabelPlacement placement;
        placement.key = LabelPlacementKey{};
        placement.countries = 2;
        std::array<std::uint8_t, 3> limits{5, 5, 5};
        const std::array<std::uint8_t, 3> none{0, 0, 0}, second{0, 0, 1}, both{0, 1, 1};
        hold_name_forms(true, false, placement, placed, limits); // the drag starts from the view
        CHECK(limits == second);
        placed[0].candidate = 1;
        hold_name_forms(true, true, placement, placed, limits); // a name that left keeps its limit
        CHECK(limits == both);
        placement.clear();
        hold_name_forms(true, true, placement, placed, limits);
        CHECK(limits == both);
        hold_name_forms(false, true, placement, placed, limits);
        CHECK(limits == none);
    }
    return TEST_MAIN_RESULT();
}
