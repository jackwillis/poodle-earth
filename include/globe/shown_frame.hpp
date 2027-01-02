// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// The frame a front end converts and shows, built from the rendered one without changing it: the
// overlays (night, measure, focused country) on a copy, then the scale and compass, then the
// refinement progress bar. Both front ends build it the same way, so what is overlaid and when
// cannot drift apart.
#pragma once
#include "globe/app.hpp"
#include "globe/framebuffer.hpp"
#include "globe/overlays.hpp"
#include "globe/render.hpp"
#include "globe/scale_overlay.hpp"
#include <cstdint>
#include <optional>
#include <vector>
namespace globe {
// Settled frames get the full overlays (night shading, country fill); frames that move or are still
// refining get the cheap ones. `job_active`: a refinement job is still stepping.
bool frame_settled(const Model& model, bool job_active);
// Native labels may be drawn: the view has settled after release (the first Refine frame on), and
// no drag holds presentation. It does not wait for refinement to finish, so names can sit over
// still-coarse terrain (owner decision, #256, 2026-12-07). Labels only: overlays, hover and the
// progress bar keep frame_settled.
bool labels_ready(const Model& model);
// Country names may follow the camera while the pointer holds an active drag. City names wait
// until the released view reaches refinement, as before.
bool country_labels_during_drag(const Model& model);
// The country names a drag showed, kept on screen after its release until the released view's
// own labels are ready (#396). Without this, the release repaint wipes them for the settle delay
// plus the first refinement band. A release that moved the view adds one to the generation
// without moving the camera, so the kept names still fit the view they are drawn on. Any later
// generation change (a new view, a resize, cancelled work) drops them, as do a new drag and the
// first presentation that may draw labels_ready() labels. redrawn() keeps names, of cities too,
// over a new generation of the same view in the same way.
class ReleasedDragNames {
  public:
    // After update() has applied a PointerUp. `shown`: the drag's last frame showed country names.
    void released(const Model& model, bool shown) {
        generation_ = shown ? std::optional<std::uint64_t>(model.generation) : std::nullopt;
    }
    // Before update(): the names placed for generation `placed` are on screen for the model's view.
    bool up(const Model& model, std::optional<std::uint64_t> placed) const {
        return placed && (keep(model) || (labels_ready(model) && *placed == model.generation));
    }
    // After update() has applied any other message. A new generation can show the view it already
    // showed: the graticule, the borders or the look changed, or finer terrain arrived. Every name
    // still stands where it would be placed again, so names that were `up` stay. `before` is the
    // camera and `generation` the generation from before the message.
    void redrawn(const Model& model, const Camera& before, std::uint64_t generation, bool up) {
        if (up && model.generation != generation && !presentation_held(model) &&
            same_projection(model.camera, before))
            generation_ = model.generation;
    }
    // True while the front end should draw the names it has instead of placing new ones.
    bool keep(const Model& model) const;
    void drop() { generation_.reset(); }

  private:
    std::optional<std::uint64_t> generation_;
};
// Progress-bar fraction 0..1 while a refinement runs (between two levels too), or -1 for no bar.
// `job` may be null.
double bar_progress(const Model& model, const RefinementJob* job);

class ShownFrame {
  public:
    // The frame to convert for `fb`: an overlay copy if any overlay is active, else `fb` itself.
    // Map furniture and the progress bar go on the copy, or into `fb` with their rows stashed, so
    // call end() once the frame has been converted. Valid until end(). `selection` is the Model's:
    // a Country is highlighted, a Place pointed at, Nothing draws neither. `view` is the Model's
    // too.
    const Framebuffer& begin(Overlays& overlays, Framebuffer& fb, const Camera& camera,
                             std::int64_t unix_seconds, bool settled, double progress,
                             const Selection& selection, const View& view);
    // A label for the scale drawn by the front end with a system font, or null for the built-in
    // digits. Not owned; keep it alive while frames are built.
    void set_scale_label(const LabelBitmap* label) { label_ = label; }
    // The units the scale is shown in (the preference); metric until set.
    void set_scale_units(Units units) { units_ = units; }
    // Puts the frame back as it was rendered.
    void end();
    // The last begin() drew overlays on a cheap (quick) copy: a settled frame should replace it.
    bool quick() const { return quick_; }
    // The last begin() drew a bar: a frame without one should replace it.
    bool bar() const { return bar_; }

  private:
    // The stashed rows: resized in begin() to width x rows, so it allocates only the first time a
    // frame needs more pixels than any before it (first bar, scale or compass at a size, or a
    // wider window). A same-size or smaller frame reuses the capacity; it is never shrunk.
    std::vector<Rgb565> stash_;
    Rgb565* rows_ = nullptr; // where the stashed rows go back
    bool quick_ = false;
    bool bar_ = false;
    const LabelBitmap* label_ = nullptr;
    Units units_ = Units::Metric;
};
} // namespace globe
