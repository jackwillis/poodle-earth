// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
#pragma once
#include "globe/countries.hpp"
#include "globe/framebuffer.hpp"
#include "globe/label_layout.hpp"
#include "globe/projection.hpp"
#include <span>
#include <vector>
namespace globe {
constexpr std::uint8_t kLastPlaceTier = 3;
// Tiers 0 and 1 are the large cities, drawn a point larger than the rest (typography.md).
constexpr std::uint8_t kLastLargeCityTier = 1;
// How far from a dot's centre a click or the pointer still means that place.
constexpr double kPlaceReachPx = 6;
class Places {
  public:
    static std::optional<Places> parse(const std::uint8_t* data, std::size_t size);
    std::uint32_t count() const { return count_; }
    std::uint32_t qid(std::uint32_t id) const;
    LatLon point(std::uint32_t id) const;
    std::string_view name(std::uint32_t id) const;
    // Size class for the zoom: 0 shows first, kLastPlaceTier last (place-format.md). GPLC v1 packs
    // carry no tiers, so every place reports the last one.
    std::uint8_t tier(std::uint32_t id) const;
    bool has_tiers() const { return has_tiers_; }
    // One candidate per place, in pack order, for the label placer: beside its dot, priority by
    // tier.
    std::vector<LabelCandidate> label_candidates() const;

  private:
    const std::uint8_t* data_ = nullptr;
    std::uint32_t count_ = 0;
    bool has_tiers_ = false;
    std::size_t text_offset_ = 0;
};
class PlaceScene {
  public:
    static std::optional<PlaceScene> create(Places data);
    // Whether the atlas marks this place with a dot at the camera's zoom: the rule its name
    // follows, max_place_tier. `draw`, `dot_boxes` and `pick` all use it, so a city without a dot
    // neither moves a name nor answers a click. The selected place is marked at every zoom: callers
    // pass it. A pack without tiers marks every place.
    bool marked(const Camera& camera, std::uint32_t id,
                std::optional<std::uint32_t> selected = std::nullopt) const;
    // The dots of the marked places. The selected one is left to draw_selected_dot, because this
    // paints the kept globe image and a selection changes without a new one.
    void draw(Framebuffer& fb, const Camera& camera) const;
    // The dot of a selected place that `draw` leaves out at this zoom; nothing for any other.
    void draw_selected_dot(Framebuffer& fb, const Camera& camera, std::uint32_t id) const;
    // Points at the selected place (#394): a small filled triangle with a black edge above its dot,
    // or below it when the window's top edge would cut it off. It stands beside the dot instead of
    // changing it, so it stays apart from the size-class and capital symbols (#88). Draws nothing
    // for an unknown id or a place behind the globe. Returns whether it drew.
    bool draw_pointer(Framebuffer& fb, const Camera& camera, std::uint32_t id, Rgb565 color) const;
    // Boxes of the dots painted at this camera, that of `pointed` included, with a pixel around
    // each, as label avoid boxes, and last the box of the pointer at `pointed` when it is drawn.
    // Only candidate and box are meaningful (candidate is the place index).
    void dot_boxes(const Camera& camera, std::vector<PlacedLabel>& out,
                   std::optional<std::uint32_t> pointed = std::nullopt) const;
    // The nearest marked place in reach of the pointer.
    std::optional<std::uint32_t> pick(const Camera& camera, ScreenPoint pointer,
                                      double radius_px = kPlaceReachPx,
                                      std::optional<std::uint32_t> selected = std::nullopt) const;

  private:
    // The last tier with a dot at this zoom.
    std::uint8_t mark_limit(const Camera& camera) const;
    Places data_;
    std::vector<Vec3> points_;
};
// The smallest tier worth a dot and a name at this zoom: only the largest cities on a whole globe,
// more as the view closes in.
std::uint8_t max_place_tier(const Camera& camera);
// Candidates for one frame, in pack order: the entries of `all` (from Places::label_candidates)
// whose tier suits the zoom, lies in first_tier..last_tier, and whose dot is in the window on the
// near side of the globe. When more than kMaxLabelCandidates qualify, the lower tiers (larger
// cities) stay, and within a tier the cities nearest the middle of the view; exact ties go to the
// lower Wikidata number. Returns how many qualified and were left out. Never allocates once `out`
// has room for kMaxLabelCandidates. The `selected` place is a candidate at every zoom, in the call
// that covers its tier, and goes before the others there.
std::size_t select_place_labels(const Places& places, std::span<const LabelCandidate> all,
                                const Camera& camera, std::vector<LabelCandidate>& out,
                                std::uint8_t first_tier = 0,
                                std::uint8_t last_tier = kLastPlaceTier,
                                std::optional<std::uint32_t> selected = std::nullopt);
constexpr int kSelectedPlacePriority = 1; // above every tier's, which are 0 and less
// The selected city's card: its coordinates from the pack, then the source note. Composed lines
// are written into `storage`.
InfoCard place_card(const Places& places, std::uint32_t id, CardLines& storage);
} // namespace globe
