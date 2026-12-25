// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
#include "globe/shown_frame.hpp"
#include "globe/compass_overlay.hpp"
#include "globe/scale_overlay.hpp"
#include <algorithm>
#include <cstring>
namespace globe {
bool frame_settled(const Model& model, bool job_active) {
    return model.stage == QualityStage::Refine &&
           (!model.refine_active || model.refine_level == model.refine_target) && !job_active;
}
bool labels_ready(const Model& model) {
    return model.stage == QualityStage::Refine && !presentation_held(model);
}
bool country_labels_during_drag(const Model& model) {
    return presentation_held(model);
}
bool ReleasedDragNames::keep(const Model& model) const {
    return generation_ && *generation_ == model.generation && !labels_ready(model) &&
           !country_labels_during_drag(model);
}
double bar_progress(const Model& model, const RefinementJob* job) {
    if (!model.refine_active)
        return -1.0;
    const double now = refine_progress(model, job != nullptr ? job->progress() : 0.0);
    return now < 1.0 ? now : -1.0;
}
const Framebuffer& ShownFrame::begin(Overlays& overlays, Framebuffer& fb, const Camera& camera,
                                     std::int64_t unix_seconds, bool settled, double progress,
                                     const Selection& selection, const View& view) {
    Framebuffer* shown = overlays.compose(fb, camera, unix_seconds, !settled, selection, view);
    quick_ = shown != nullptr && !settled;
    bar_ = progress >= 0.0 && fb.height() >= kProgressBarRows;
    rows_ = nullptr;
    // Stash the bottom rows touched by map furniture when composing directly into the render.
    const int scale_rows = scale_overlay_rows(fb.width(), fb.height());
    const int compass_rows = compass_overlay_rows(fb.width(), fb.height());
    const auto north = compass_rows > 0 ? compass_north(camera) : std::nullopt;
    const int rows = std::max({bar_ ? kProgressBarRows : 0, scale_rows, north ? compass_rows : 0});
    if (rows > 0) {
        if (shown == nullptr) {
            const std::size_t count = static_cast<std::size_t>(fb.width()) * rows;
            rows_ = fb.data() + static_cast<std::size_t>(fb.height() - rows) *
                                    static_cast<std::size_t>(fb.stride());
            stash_.resize(count);
            std::memcpy(stash_.data(), rows_, count * sizeof(Rgb565));
            shown = &fb;
        }
        if (scale_rows > 0)
            draw_center_scale(*shown, camera, label_, units_);
        if (north)
            draw_compass_rose(*shown, *north);
        if (bar_)
            draw_progress_bar(*shown, progress);
    }
    return shown != nullptr ? *shown : fb;
}
void ShownFrame::end() {
    if (rows_ != nullptr)
        std::memcpy(rows_, stash_.data(), stash_.size() * sizeof(Rgb565));
    rows_ = nullptr;
}
} // namespace globe
