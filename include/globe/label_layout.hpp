// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "globe/projection.hpp"

namespace globe {

enum class LabelRole : std::uint8_t { area, point };
// Where the box sits against the anchor: centred on it, or to its right with a gap so a point
// marker stays visible.
enum class LabelSide : std::uint8_t { center, right };

class CountryScene;

struct LabelCandidate {
    Vec3 anchor; // Earth-centered unit vector.
    std::string_view text;
    LabelRole role;
    int priority; // Higher first, ties in input order.
    LabelSide side = LabelSide::center;
    // Wider than this many pixels wraps at spaces into up to kMaxLabelLines lines. 0 means never.
    int max_width = 0;
    // The caller's own index for this candidate (a city's pack record), carried through so a
    // placed label can be traced back after the batch was filtered. Not read by the placer.
    std::uint32_t source = 0;
    // Other ways to write the name, each shorter than the one before it. Must outlive the
    // candidate. GCC warns about callers that leave it out unless it has an initializer.
    std::span<const std::string_view> shorter{}; // NOLINT(readability-redundant-member-init)
    // The longest form it may take now: 0 is the full name. See label_form().
    std::uint8_t longest = 0;
    // Whether it claims its space ahead of the first-class cities (see map_names.hpp), and steps
    // farther aside than other names before it is left out (see place_labels).
    bool leading = false;
    // Looks for a free spot as a leading label does, but never one whose middle lies on another
    // country (see place_label).
    bool roams = false;
};
// The candidate's name in form 0 (`text`), 1 (`shorter[0]`) and so on; empty past the last form.
inline std::string_view label_form(const LabelCandidate& candidate, std::size_t form) {
    if (form == 0)
        return candidate.text;
    return form <= candidate.shorter.size() ? candidate.shorter[form - 1] : std::string_view{};
}

// Conservative painted bounds in pixels, relative to the baseline origin.
// Horizontal bearings may be negative. Ascent and descent are nonnegative.
struct LabelMetrics {
    int left, right, ascent, descent;
};

using MeasureLabel = std::optional<LabelMetrics> (*)(void*, std::string_view, LabelRole);

struct LabelBox {
    int left, top, right, bottom; // Half-open pixel rectangle.
    bool operator==(const LabelBox&) const = default;
};

constexpr std::size_t kMaxLabelLines = 3;
// Default wrap widths in pixels for country and city names (owner, 2026-11-19; first guesses).
constexpr int kCountryLabelWidth = 80;
constexpr int kCityLabelWidth = 64;

// One line of a wrapped label: a slice of the candidate text and the baseline x it is drawn at.
struct LabelLine {
    std::uint8_t begin = 0, length = 0;
    std::int16_t x = 0;
    bool operator==(const LabelLine&) const = default;
};

struct PlacedLabel {
    std::size_t candidate;
    int baseline_x, baseline_y; // First (or only) line.
    LabelBox box;
    // line_count 0 is a single line of the whole text at baseline_x. Otherwise `lines` hold each
    // line's slice and baseline x, and baseline y advances by line_pitch.
    std::uint8_t line_count = 0;
    std::int16_t line_pitch = 0;
    std::array<LabelLine, kMaxLabelLines> lines{};
    std::uint8_t form = 0; // which label_form() of the candidate was measured; draw that one
    bool operator==(const PlacedLabel&) const = default;
};

// Where to draw one run of text.
struct LabelRun {
    std::string_view text;
    int x, y;
};
// Expands a placed label into the runs to draw, for its candidate's text: one for a single line,
// up to kMaxLabelLines for a wrapped one. Returns how many were written.
std::size_t label_runs(const PlacedLabel& placed, std::string_view text,
                       std::array<LabelRun, kMaxLabelLines>& out);

constexpr std::size_t kMaxLabelCandidates = 256;
// A bound on storage, not on what a reader sees: names must run out of room before they run out of
// slots, or a country is left out beside empty space. The shipped countries need at most 116, on a
// 1600x1200 globe.
constexpr std::size_t kMaxPlacedLabels = 128;

// Where a label's anchor falls in the window, or nothing when it is behind the globe or outside the
// window: place_labels never places such a label, so a caller may leave it out of the batch.
std::optional<ScreenPoint> label_point(const Camera& camera, Vec3 anchor);

// Uses the shown frame camera. Caller preselects at most kMaxLabelCandidates; oversized
// batches return zero. Output capacity is the requested cap, clamped to kMaxPlacedLabels.
// A provider returns nullopt for an unavailable run. No text is retained; output indexes
// the input batch. Input and output storage must not overlap.
//
// `avoid` holds boxes the caller wants kept clear: labels placed by an earlier call, or marker
// dots. A label beside its anchor is dropped if it would overlap one, and keeps kNeighbourGap
// pixels from every other box. A centred label that covers one of them tries one step up, down,
// right or left, in that order, and takes the first spot that fits the view and is clear of
// `avoid` and of labels already placed; if none is, it is omitted. A step is half the label's
// size plus kDuckMargin, at most kMaxLabelShift pixels, measured from the unmoved position, so a
// placed label's centre is never more than kMaxLabelShift pixels from where it would sit
// unmoved. This bounds how far a name strays; it does not keep the name inside its country.
// Overlap with labels placed in this call still drops a label, as before.
//
// A leading country (`leading`) tries harder, so that a city's dot does not leave it unnamed
// (owner, 2027-01-02, #38). It also steps away from labels placed in this call. Before the four
// plain steps above it tries them and the corners, then the eight directions every
// kLeadingLabelStep pixels up to kLeadingLabelShift, taking only a spot whose middle is nearer its
// own anchor than any other anchor in `candidates`: a name must not come to stand on a neighbour.
//
// `first` lists candidate indexes (into `candidates`) placed before all the others, in priority
// order among themselves; the rest follow in priority order. A held drag passes the country names
// shown in its previous frame, so a shown name keeps its place, and its slot under the cap, while
// neighbours and dots shift (#346). Indexes outside the batch are ignored.
//
// A label is tried in each of its forms, from `longest` down to the shortest, and takes the first
// that fits; PlacedLabel::form says which. Only then is the next label considered.
constexpr int kNeighbourGap = 2;
constexpr int kMarkerGap = 4;
constexpr int kDuckMargin = 4;
constexpr int kMaxLabelShift = 12; // owner choice, 2026-12-07 (#38)
constexpr int kLeadingLabelShift = 20, kLeadingLabelStep = 4;
std::size_t place_labels(const Camera& camera, std::span<const LabelCandidate> candidates,
                         MeasureLabel measure, void* context, std::span<PlacedLabel> output,
                         std::span<const PlacedLabel> avoid = {},
                         std::span<const std::size_t> first = {});

// Places candidate `index` alone, as place_labels would with `names` already placed by the same
// call. `land` is where a label that `roams` learns whose country a spot is on; `index` is the
// country's row. Without `land` such a label keeps to the rule of the leading ones.
std::optional<PlacedLabel>
place_label(const Camera& camera, std::span<const LabelCandidate> candidates, std::size_t index,
            MeasureLabel measure, void* context, std::span<const PlacedLabel> names,
            std::span<const PlacedLabel> avoid = {}, const CountryScene* land = nullptr);

// Moves labels placed under camera `from` to follow their anchors under camera `to`, in place,
// without measuring or choosing names again (#346 cadence experiment). Each label keeps its offset
// from its anchor, including any step place_labels took to clear a dot, so it lands where
// place_labels would put it at that offset. A label is dropped when its anchor turns away or leaves
// the pane, when its box no longer fits the view, or when it overlaps a label kept before it (with
// kNeighbourGap for a label beside its marker) or one of `ahead`: labels of another list, already
// moved to `to`, that keep their space first. Kept labels close up in their old order. Boxes such
// as dots are not checked. `placed` indexes `candidates`. Returns how many remain.
std::size_t reattach_labels(const Camera& from, const Camera& to,
                            std::span<const LabelCandidate> candidates,
                            std::span<PlacedLabel> placed, std::span<const PlacedLabel> ahead = {});

} // namespace globe
