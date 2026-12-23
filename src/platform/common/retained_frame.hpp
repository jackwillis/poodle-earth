// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
#pragma once
#include <cstdint>
namespace globe {
// Retained-frame presentation rules shared by the native frontends (#256, #263, #267).
//
// Each frontend keeps one native image (the X11 XImage, the Classic GWorld) and decides when the
// working framebuffer may be converted into it. The image is *approved* once a conversion of a
// presentable frame into the installed surface completes: every moving frame, and any frame
// converted while presentation is not held. Approval belongs to the surface, not to a render
// generation: replacing the surface or a failed conversion ends it, a new generation does not,
// because the approved image is still what the reader last saw. Only the adapter can say whether
// its image is approved, so it passes that in as a fact. These functions decide; the adapter
// keeps its surfaces, locks, conversion, pacing and label drawing.
//
// While a drag holds presentation, refinement keeps working ahead of the approved image. Nothing
// may convert the working frame then. A repaint shows the approved image again, and a requested
// overlay or name change takes effect at the next eligible presentation (#263, 2026-12-14).

// An uncover or expose. `may_convert`: the adapter could convert the working frame now if
// presentation allowed it (for example, no capture is pending and the window is frontmost).
enum class RetainedRepaint : std::uint8_t { LeaveBackground, Replay, Convert };
constexpr RetainedRepaint retained_repaint(bool held, bool may_convert, bool has_image) {
    if (!held && may_convert)
        return RetainedRepaint::Convert;
    return has_image ? RetainedRepaint::Replay : RetainedRepaint::LeaveBackground;
}

// A requested overlay or label change on the current view. `Defer`: keep the setting and mark the
// working frame ahead of the approved image. `AwaitRedraw`: a pending render will present it.
enum class RetainedReshow : std::uint8_t { Defer, AwaitRedraw, Convert };
constexpr RetainedReshow retained_reshow(bool held, bool redraw) {
    if (held)
        return RetainedReshow::Defer;
    return redraw ? RetainedReshow::AwaitRedraw : RetainedReshow::Convert;
}

// Pointer release. Publish the working frame now if it is ahead of the approved image (deferred
// overlays, refinement withheld while held, including a job that already finished), unless a
// render is pending or the adapter cannot present. `was_held` is read before the release.
constexpr bool retained_publish_on_release(bool was_held, bool moving, bool ahead, bool redraw,
                                           bool can_present) {
    return (was_held || !moving) && ahead && !redraw && can_present;
}
} // namespace globe
