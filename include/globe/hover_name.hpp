// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "globe/label_layout.hpp"
#include "globe/overlays.hpp"
#include "globe/projection.hpp"

namespace globe {

// Hover names for city dots whose name is not on the map (#220). Presentation only: nothing here
// touches the Model, a selection or a card, and no clock is read; the caller passes the time.
constexpr std::uint64_t kHoverDwellMs = 500;
// The pointer may wander this many pixels (either axis) without restarting the dwell.
constexpr double kHoverJitterPx = 3;

// How long the pointer has rested in one place. Time only moves when the caller says so.
class HoverDwell {
  public:
    // The pointer is at `at` at `now_ms`. Returns true when this starts a new dwell (first sight,
    // or it moved beyond the jitter); a pointer that stays put keeps its original start.
    bool rest(ScreenPoint at, std::uint64_t now_ms);
    // Forget this position when the pointer leaves.
    void reset() { state_ = State::idle; }
    // A new frame or temporary unavailability rearms an ordinary rest, but an explicit
    // click/key dismissal stays quiet at this position until the pointer moves.
    void invalidate() {
        if (state_ != State::dismissed)
            reset();
    }
    // The dwell has run its course and not yet been taken.
    bool ready(std::uint64_t now_ms) const;
    // Marks the ready dwell as taken, so it is not offered again until the pointer moves.
    void take() { state_ = State::taken; }
    // Gives up on this spot, whatever the state: nothing is offered here until the pointer moves
    // beyond the jitter (a click or a key press), even across frame changes.
    void dismiss(ScreenPoint at) {
        state_ = State::dismissed;
        at_ = at;
    }
    // When to look again, for the event loop's sleep; empty if no dwell is pending.
    std::optional<std::uint64_t> due_ms() const;
    ScreenPoint at() const { return at_; }

  private:
    enum class State : std::uint8_t { idle, waiting, taken, dismissed };
    State state_ = State::idle;
    ScreenPoint at_{0, 0};
    std::uint64_t start_ms_ = 0;
};

// Appends the pack record index of every placed label to `drawn` (no duplicates are removed).
// `candidates` is the batch handed to the placer, `placed` what it returned.
void note_drawn_cities(std::span<const LabelCandidate> candidates,
                       std::span<const PlacedLabel> placed, std::vector<std::uint32_t>& drawn);

// The city whose name a tooltip should give at `pointer`: the dot a click there would open (same
// pick, so hover and click agree), unless its name is among `drawn`. Empty off the globe, while
// measuring, and where no dot is. `selection` is the Model's.
std::optional<std::uint32_t> hover_city(const Overlays& overlays, const Camera& camera,
                                        ScreenPoint pointer, std::span<const std::uint32_t> drawn,
                                        const Selection& selection = {}, bool measuring = false);

} // namespace globe
