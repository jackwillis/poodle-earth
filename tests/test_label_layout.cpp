// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
#include <array>
#include <cmath>
#include <limits>

#include "check.hpp"
#include "globe/label_layout.hpp"

using namespace globe;

namespace {

std::optional<LabelMetrics> measure(void* context, std::string_view text, LabelRole role) {
    ++*static_cast<int*>(context);
    if (text == "missing") {
        return std::nullopt;
    }
    if (text == "invalid") {
        return LabelMetrics{0, 4, std::numeric_limits<int>::max(), 2};
    }
    return LabelMetrics{-2, static_cast<int>(text.size()) * (role == LabelRole::area ? 5 : 3) - 2,
                        6, 2};
}

// An axis-aligned camera lets the fixture specify screen coordinates without trig.
Vec3 anchor(const Camera& camera, int x, int y) {
    const double dx = (x - camera.center_x) / camera.radius_px;
    const double dy = (camera.center_y - y) / camera.radius_px;
    return {dx, dy, std::sqrt(1 - dx * dx - dy * dy)};
}

} // namespace

int main() {
    const Camera camera{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, 64, 64, 64, 100, 128};
    const auto at = [&](int x, int y, std::string_view text, int priority,
                        LabelRole role = LabelRole::area) {
        return LabelCandidate{anchor(camera, x, y), text, role, priority};
    };
    const std::array<LabelCandidate, 11> candidates{
        at(64, 64, "same", 1), // Overlapped by the higher priority label.
        at(64, 64, "map!", 10),
        at(84, 64, "edge", 10), // Touching boxes are allowed; tie uses input order.
        at(99, 48, "view", 20), // Only the box exceeds the viewport.
        at(39, 8, "x", 20),     // Only a corner exceeds the limb.
        LabelCandidate{{0, 0, -1}, "back", LabelRole::area, 20},
        at(52, 94, "A long label which cannot fit inside this view", 20),
        at(30, 64, "missing", 20),
        at(30, 64, "invalid", 20),
        at(30, 64, "p", 0, LabelRole::point),
        at(104, 64, "off", 20), // Anchor outside the viewport.
    };
    constexpr std::array expected{
        PlacedLabel{1, 56, 66, {54, 60, 74, 68}},
        PlacedLabel{2, 76, 66, {74, 60, 94, 68}},
        PlacedLabel{9, 31, 66, {29, 60, 32, 68}},
    };

    std::array<PlacedLabel, 4> placed{};
    int calls = 0;
    CHECK(place_labels(camera, candidates, measure, &calls, placed) == expected.size());
    for (std::size_t i = 0; i < expected.size(); ++i) {
        CHECK(placed[i] == expected[i]);
    }
    CHECK(calls == 9);
    CHECK(placed.back() == PlacedLabel{});

    calls = 0;
    CHECK(place_labels(camera, candidates, measure, &calls, std::span(placed).first(1)) == 1);
    CHECK(placed[0] == expected[0]);
    CHECK(calls == 6);
    CHECK(place_labels(camera, candidates, measure, &calls, {}) == 0);
    CHECK(calls == 6);

    std::array<LabelCandidate, kMaxLabelCandidates + 1> many{};
    std::array<PlacedLabel, kMaxPlacedLabels + 1> large_output{};
    CHECK(place_labels(camera, many, measure, &calls, large_output) == 0);
    CHECK(calls == 6);

    for (std::size_t i = 0; i < large_output.size(); ++i) {
        many[i] = at(32 + static_cast<int>(i % 13) * 5, 24 + static_cast<int>(i / 13) * 8, "p", 0,
                     LabelRole::point);
    }
    calls = 0;
    CHECK(place_labels(camera, std::span(many).first(kMaxLabelCandidates), measure, &calls,
                       large_output) == kMaxPlacedLabels);
    CHECK(calls == static_cast<int>(kMaxPlacedLabels));
    CHECK(large_output.back() == PlacedLabel{});

    // `first` (#346): listed candidates go before all others. "same" (priority 1) now keeps the
    // spot "map!" (priority 10) would take, and "map!" is dropped as the overlapping one; the rest
    // of the order is unchanged. Indexes outside the batch are ignored.
    {
        const std::array<std::size_t, 2> keep{0, 99};
        std::array<PlacedLabel, 4> sticky{};
        CHECK(place_labels(camera, candidates, measure, &calls, sticky, {}, keep) == 3);
        CHECK(sticky[0] == (PlacedLabel{0, 56, 66, {54, 60, 74, 68}}));
        CHECK(sticky[1] == expected[1] && sticky[2] == expected[2]);
        const std::array<std::size_t, 1> outside{99};
        CHECK(place_labels(camera, candidates, measure, &calls, sticky, {}, outside) == 3);
        for (std::size_t i = 0; i < expected.size(); ++i)
            CHECK(sticky[i] == expected[i]);
    }
    // A listed candidate also keeps its slot under the cap: with one more equal point than the
    // cap, listing the last places it and drops the one before it instead.
    {
        const std::array<std::size_t, 1> keep{kMaxPlacedLabels};
        CHECK(place_labels(camera, std::span(many).first(kMaxPlacedLabels + 1), measure, &calls,
                           std::span(large_output).first(kMaxPlacedLabels), {},
                           keep) == kMaxPlacedLabels);
        CHECK(large_output[0].candidate == kMaxPlacedLabels);
        bool dropped = true;
        for (std::size_t i = 0; i < kMaxPlacedLabels; ++i)
            dropped &= large_output[i].candidate != kMaxPlacedLabels - 1;
        CHECK(dropped);
    }

    // A label beside its marker sits to the right with a gap, keeps clear of neighbours and of
    // labels an earlier call placed.
    const auto beside = [&](int x, int y, std::string_view text, int priority) {
        return LabelCandidate{anchor(camera, x, y), text, LabelRole::point, priority,
                              LabelSide::right};
    };
    std::array<PlacedLabel, 4> side_out{};
    const std::array lone{beside(64, 64, "dot", 0)};
    CHECK(place_labels(camera, lone, measure, &calls, side_out) == 1);
    CHECK(side_out[0] == (PlacedLabel{0, 70, 66, {68, 60, 77, 68}}));
    // 77 is the first free column; a box starting at 78 is within the two pixel gap.
    const std::array crowded{beside(64, 64, "dot", 2), beside(74, 64, "dot", 1),
                             beside(75, 64, "dot", 0)};
    side_out = {};
    CHECK(place_labels(camera, crowded, measure, &calls, side_out) == 2);
    CHECK(side_out[0].candidate == 0 && side_out[1].candidate == 2);
    std::array<PlacedLabel, 4> first_pass{};
    CHECK(place_labels(camera, std::span(candidates).first(2), measure, &calls, first_pass) == 1);
    side_out = {};
    CHECK(place_labels(camera, lone, measure, &calls, side_out, std::span(first_pass).first(1)) ==
          0);
    const std::array<PlacedLabel, 1> elsewhere{PlacedLabel{0, 0, 0, {0, 0, 4, 4}}};
    CHECK(place_labels(camera, lone, measure, &calls, side_out, elsewhere) == 1);

    // A centred label ducks the boxes in `avoid`: up first, then down, right, left; with nowhere
    // clear it is dropped. Overlap with another label still drops it. "dot" is 7+2 wide, 8 high.
    const auto centred = [&](int x, int y, std::string_view text, int priority) {
        return LabelCandidate{anchor(camera, x, y), text, LabelRole::point, priority};
    };
    const std::array<PlacedLabel, 1> dot{PlacedLabel{0, 0, 0, {60, 60, 68, 68}}};
    const std::array<LabelCandidate, 1> one{centred(64, 64, "dot", 0)};
    std::array<PlacedLabel, 2> duck{};
    CHECK(place_labels(camera, one, measure, &calls, duck, dot) == 1);
    CHECK(duck[0].box == (LabelBox{60, 52, 69, 60})); // up by 4 + 4, touching the dot's top edge
    const std::array<PlacedLabel, 2> up_taken{dot[0], PlacedLabel{0, 0, 0, {58, 50, 72, 61}}};
    CHECK(place_labels(camera, one, measure, &calls, duck, up_taken) == 1);
    CHECK(duck[0].box == (LabelBox{60, 68, 69, 76})); // up is taken, so down
    const std::array<PlacedLabel, 3> boxed{dot[0], PlacedLabel{0, 0, 0, {58, 50, 72, 59}},
                                           PlacedLabel{0, 0, 0, {58, 69, 72, 80}}};
    CHECK(place_labels(camera, one, measure, &calls, duck, boxed) == 1);
    CHECK(duck[0].box == (LabelBox{68, 60, 77, 68})); // up and down taken, so right
    const std::array<PlacedLabel, 1> everywhere{PlacedLabel{0, 0, 0, {0, 0, 128, 128}}};
    CHECK(place_labels(camera, one, measure, &calls, duck, everywhere) == 0);

    // Steps are capped at kMaxLabelShift (#38). The view is 100 wide with a disc of radius 64. A
    // 60-pixel area name has an uncapped sideways step of 34; left, that would put its box at
    // 0..60, outside the disc. Capped, it moves 12 left and clears a dot near its right end (a step
    // right would leave the view). Blockers above and below rule out the vertical steps.
    const auto area = [&](int x, int y, std::string_view text, int max_width = 0) {
        LabelCandidate candidate{anchor(camera, x, y), text, LabelRole::area, 0};
        candidate.max_width = max_width;
        return candidate;
    };
    const auto shift = [](const LabelBox& box, int x, int y) {
        return std::hypot((box.left + box.right) / 2.0 - x, (box.top + box.bottom) / 2.0 - y);
    };
    const std::array<LabelCandidate, 1> wide{area(64, 64, "wwwwwwwwwwww")}; // box 34..94 x 60..68
    const std::array<PlacedLabel, 3> right_dot{PlacedLabel{0, 0, 0, {88, 61, 92, 65}},
                                               PlacedLabel{0, 0, 0, {20, 50, 98, 59}},
                                               PlacedLabel{0, 0, 0, {20, 69, 98, 80}}};
    CHECK(place_labels(camera, wide, measure, &calls, duck, right_dot) == 1);
    CHECK(duck[0].box == (LabelBox{22, 60, 82, 68}));
    CHECK(shift(duck[0].box, 64, 64) <= kMaxLabelShift);
    // A 40-pixel name with a dot under its anchor: the uncapped 24-pixel step left (box 20..60)
    // would clear it, but no step of 12 does, so the name is omitted rather than moved further.
    const std::array<LabelCandidate, 1> medium{area(64, 64, "wwwwwwww")}; // box 44..84 x 60..68
    const std::array<PlacedLabel, 3> centre_dot{PlacedLabel{0, 0, 0, {62, 61, 66, 65}},
                                                right_dot[1], right_dot[2]};
    CHECK(place_labels(camera, medium, measure, &calls, duck, centre_dot) == 0);
    // A leading country goes on to 16 and 20 pixels: 16 up still meets the upper blocker, 20 does
    // not.
    std::array<LabelCandidate, 1> leader = medium;
    leader[0].leading = true;
    CHECK(place_labels(camera, leader, measure, &calls, duck, centre_dot) == 1);
    CHECK(duck[0].box == (LabelBox{44, 40, 84, 48}));
    // Not to a spot nearer another anchor, even that of a country with no name to place: with one
    // above, it goes 20 down instead.
    const std::array<LabelCandidate, 2> neighbour{leader[0], area(64, 40, "")};
    CHECK(place_labels(camera, neighbour, measure, &calls, duck, centre_dot) == 1);
    CHECK(duck[0].box == (LabelBox{44, 80, 84, 88}));
    // It also steps away from a name placed in this call, where another name is left out.
    std::array<LabelCandidate, 2> meeting{area(64, 52, "aaaa"), area(64, 56, "bbbb")};
    meeting[0].priority = 1;
    CHECK(place_labels(camera, meeting, measure, &calls, duck) == 1);
    meeting[1].leading = true;
    CHECK(place_labels(camera, meeting, measure, &calls, duck) == 2);
    CHECK(duck[1].box == (LabelBox{54, 60, 74, 68}));
    // A three-line name is 24 high: the uncapped step up would be 16; capped, it is 12.
    const std::array<LabelCandidate, 1> tall{area(64, 64, "aaaa bbbb cccc", 25)}; // 54..74 x 52..76
    const std::array<PlacedLabel, 1> low_dot{PlacedLabel{0, 0, 0, {60, 70, 64, 74}}};
    CHECK(place_labels(camera, tall, measure, &calls, duck, low_dot) == 1);
    CHECK(duck[0].box == (LabelBox{54, 40, 74, 64}));
    CHECK(shift(duck[0].box, 64, 64) <= kMaxLabelShift);

    // Each step must also clear labels placed earlier in the same call. "aaaa" (priority 1) is
    // placed first at 54..74 x 48..56. "bbbb" covers the dot; its step up (52..60) is inside the
    // disc and clear of the dot but overlaps "aaaa", so it takes the step down (68..76).
    std::array<LabelCandidate, 2> stacked{area(64, 52, "aaaa"), area(64, 64, "bbbb")};
    stacked[0].priority = 1;
    const std::array<PlacedLabel, 1> mid_dot{PlacedLabel{0, 0, 0, {62, 61, 66, 65}}};
    CHECK(place_labels(camera, stacked, measure, &calls, duck, mid_dot) == 2);
    CHECK(duck[0].box == (LabelBox{54, 48, 74, 56}));
    CHECK(duck[1].box == (LabelBox{54, 68, 74, 76}));
    // Each step must stay inside the globe disc. Near the upper-left limb, "cccc" (24..44 x 20..28)
    // covers a dot; its step up (24..44 x 12..20) is inside the view and clear of the dot, but its
    // far corner is outside the disc, so it takes the step down.
    const std::array<LabelCandidate, 1> near_limb{area(34, 24, "cccc")};
    const std::array<PlacedLabel, 1> limb_dot{PlacedLabel{0, 0, 0, {32, 21, 36, 25}}};
    CHECK(place_labels(camera, near_limb, measure, &calls, duck, limb_dot) == 1);
    CHECK(duck[0].box == (LabelBox{24, 28, 44, 36}));
    // Each step must stay inside the view. "dddd" (74..94 x 60..68) has its vertical steps blocked;
    // its step right (86..106) is inside the disc and clear of the dot but past the view's right
    // edge at 100, and its step left still covers the dot, so it is omitted.
    const std::array<LabelCandidate, 1> near_edge{area(84, 64, "dddd")};
    const std::array<PlacedLabel, 3> edge_dot{PlacedLabel{0, 0, 0, {76, 61, 80, 65}},
                                              PlacedLabel{0, 0, 0, {70, 50, 98, 59}},
                                              PlacedLabel{0, 0, 0, {70, 69, 98, 80}}};
    CHECK(place_labels(camera, near_edge, measure, &calls, duck, edge_dot) == 0);

    // Wrapping: a name wider than max_width breaks at spaces, at most three lines; centred labels
    // centre each line, labels beside a dot align left; a long single word stays whole.
    const auto wrapping = [&](int x, int y, std::string_view text, LabelRole role, LabelSide side,
                              int max_width) {
        return LabelCandidate{anchor(camera, x, y), text, role, 0, side, max_width};
    };
    const auto run_one = [&](const LabelCandidate& candidate, PlacedLabel& result) {
        const std::array one_label{candidate};
        std::array<PlacedLabel, 1> out{};
        const auto n = place_labels(camera, one_label, measure, &calls, out);
        result = out[0];
        return n;
    };
    PlacedLabel wrapped_label;
    std::array<LabelRun, kMaxLabelLines> runs;
    CHECK(run_one(wrapping(64, 64, "aaaa bbbb cccc", LabelRole::area, LabelSide::center, 45),
                  wrapped_label) == 1);
    CHECK(wrapped_label.box == (LabelBox{42, 56, 87, 72}));
    CHECK(label_runs(wrapped_label, "aaaa bbbb cccc", runs) == 2);
    CHECK(runs[0].text == "aaaa bbbb" && runs[0].x == 44 && runs[0].y == 62);
    CHECK(runs[1].text == "cccc" && runs[1].x == 56 && runs[1].y == 70);
    CHECK(run_one(wrapping(64, 64, "aa bb", LabelRole::point, LabelSide::right, 9),
                  wrapped_label) == 1);
    CHECK(label_runs(wrapped_label, "aa bb", runs) == 2);
    CHECK(runs[0].text == "aa" && runs[1].text == "bb" && runs[0].x == 70 && runs[1].x == 70);
    CHECK(run_one(wrapping(64, 64, "a b c d e f", LabelRole::point, LabelSide::center, 5),
                  wrapped_label) == 1);
    CHECK(label_runs(wrapped_label, "a b c d e f", runs) == 3);
    CHECK(runs[0].text == "a" && runs[1].text == "b" && runs[2].text == "c d e f");
    CHECK(run_one(wrapping(64, 64, "longword", LabelRole::area, LabelSide::center, 10),
                  wrapped_label) == 1);
    CHECK(label_runs(wrapped_label, "longword", runs) == 1 && runs[0].text == "longword");
    CHECK(run_one(wrapping(64, 64, "aaaa bbbb", LabelRole::area, LabelSide::center, 0),
                  wrapped_label) == 1 &&
          wrapped_label.line_count == 0);

    // reattach_labels (#346 cadence experiment). A pan of the globe centre by 6 pixels moves every
    // label by exactly 6 pixels, wrapped lines and dot-clearing steps included.
    {
        Camera panned = camera;
        panned.center_x += 6;
        const auto shifted = [](PlacedLabel label, int dx) {
            label.box.left += dx;
            label.box.right += dx;
            label.baseline_x += dx;
            for (std::size_t i = 0; i < label.line_count; ++i)
                label.lines[i].x = static_cast<std::int16_t>(label.lines[i].x + dx);
            return label;
        };
        const std::array<LabelCandidate, 3> three{
            at(40, 40, "aa", 5),
            wrapping(64, 90, "aaaa bbbb cccc", LabelRole::area, LabelSide::center, 45),
            at(64, 64, "map!", 1),
        };
        // A dot at the centre makes "map!" step away from it.
        const std::array dot{PlacedLabel{0, 0, 0, {62, 62, 66, 66}}};
        std::array<PlacedLabel, 3> out{};
        CHECK(place_labels(camera, three, measure, &calls, out, dot) == 3);
        // Placed in priority order: "aa", "map!", then the wrapped name.
        CHECK(out[1].candidate == 2 && out[1].box.top != 60); // stepped off the dot
        CHECK(out[2].candidate == 1 && out[2].line_count == 2);
        const auto before = out;
        CHECK(reattach_labels(camera, panned, three, out) == 3);
        for (std::size_t i = 0; i < 3; ++i)
            CHECK(out[i] == shifted(before[i], 6));

        // Dropped: an anchor that leaves the pane, a box that leaves it, an index outside the
        // batch. The rest close up in order.
        Camera far = camera;
        far.center_x += 50; // "aa" moves to 90 and its box still fits; the others leave the pane
        auto moved = before;
        moved[2].candidate = 7; // not in the batch
        CHECK(reattach_labels(camera, far, three, moved) == 1);
        CHECK(moved[0] == shifted(before[0], 50));
        // Anchor still on the pane (x 98 of 100), box past its right edge: dropped.
        Camera edge = camera;
        edge.center_x += 58;
        moved = before;
        CHECK(reattach_labels(camera, edge, std::span(three), std::span(moved).first(1)) == 0);

        // Turning the globe away hides every anchor on the near side.
        Camera turned = camera;
        turned.right = {-1, 0, 0};
        turned.forward = {0, 0, -1};
        moved = before;
        CHECK(reattach_labels(camera, turned, three, moved) == 0);
    }
    // A small turn about the vertical axis: each reattached label lands where place_labels puts it
    // under the new camera, so the anchor offset survives truncation to whole pixels.
    {
        const double a = 0.05;
        Camera turned = camera;
        turned.right = {std::cos(a), 0, -std::sin(a)};
        turned.forward = {std::sin(a), 0, std::cos(a)};
        for (const auto& c : {at(40, 50, "west", 1), at(64, 64, "map!", 1), at(80, 90, "ee", 1)}) {
            const std::array one{c};
            std::array<PlacedLabel, 1> moved{}, fresh{};
            CHECK(place_labels(camera, one, measure, &calls, moved) == 1);
            CHECK(reattach_labels(camera, turned, one, moved) == 1);
            CHECK(place_labels(turned, one, measure, &calls, fresh) == 1);
            CHECK(moved[0] == fresh[0]);
        }
    }
    // Overlap after a move drops the later label: centred labels may touch, a label beside its
    // marker keeps kNeighbourGap pixels from the ones kept before it.
    {
        const std::array<LabelCandidate, 3> pair{
            at(40, 64, "a", 1),
            at(60, 64, "b", 1),
            LabelCandidate{anchor(camera, 60, 64), "c", LabelRole::point, 1, LabelSide::right},
        };
        std::array<PlacedLabel, 2> touching{PlacedLabel{0, 0, 0, {30, 60, 50, 68}},
                                            PlacedLabel{1, 0, 0, {50, 60, 70, 68}}};
        CHECK(reattach_labels(camera, camera, pair, touching) == 2);
        std::array<PlacedLabel, 2> crossing{PlacedLabel{0, 0, 0, {30, 60, 50, 68}},
                                            PlacedLabel{1, 0, 0, {49, 60, 69, 68}}};
        CHECK(reattach_labels(camera, camera, pair, crossing) == 1 && crossing[0].candidate == 0);
        std::array<PlacedLabel, 2> beside{PlacedLabel{0, 0, 0, {30, 60, 50, 68}},
                                          PlacedLabel{2, 0, 0, {51, 60, 60, 68}}};
        CHECK(reattach_labels(camera, camera, pair, beside) == 1);
    }
    // Shorter forms (#342): the first that fits, longest first, starting at `longest`.
    {
        const auto view = make_camera({{0, 0}, 0, 100, 240, 240});
        CHECK(view.has_value());
        const auto width = [](void*, std::string_view text,
                              LabelRole) -> std::optional<LabelMetrics> {
            return LabelMetrics{0, static_cast<int>(text.size()) * 10, 8, 2};
        };
        const std::string_view shorter[] = {"Longish", "Abc"};
        LabelCandidate label{{0, 0, 1}, "Long name", LabelRole::area, 0};
        label.anchor = to_unit_vector({0, 0});
        label.shorter = shorter;
        const auto form = [&](int left, int right) {
            // Two walls beside the anchor, too tall to step over.
            const PlacedLabel walls[] = {{0, 0, 0, {0, 0, 120 - left, 240}},
                                         {0, 0, 0, {120 + right, 0, 240, 240}}};
            PlacedLabel out[1];
            const std::span<const LabelCandidate> one(&label, 1);
            return place_labels(*view, one, width, nullptr, out, walls) == 1
                       ? static_cast<int>(out[0].form)
                       : -1;
        };
        CHECK(form(60, 60) == 0 && form(40, 40) == 1 && form(20, 20) == 2 && form(10, 10) == -1);
        label.longest = 1;
        CHECK(form(60, 60) == 1 && form(20, 20) == 2);
        label.longest = 2;
        CHECK(form(60, 60) == 2 && label_form(label, 2) == "Abc" && label_form(label, 3).empty());
    }
    return TEST_MAIN_RESULT();
}
