// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
#include "globe/refine_runner.hpp"
#include "globe/terrain.hpp"
namespace globe {
// A terrain job draws a grid with the dimensions the model chose its level for. Both front ends
// register what they can supply through RegisterElevation; a level with nothing registered draws
// vectors only. Dimensions are what the model chose by; two packs of one size are not told apart.
static bool grid_matches(const Model& model, const RenderQuality& quality,
                         const TerrainScene* terrain) {
    if (!quality.terrain)
        return true; // the job ignores terrain
    const ElevationLevel none{};
    const auto& wanted = quality.elevation_level < kElevationLevels
                             ? model.elevations[quality.elevation_level]
                             : none;
    if (terrain == nullptr)
        return wanted.width == 0;
    return terrain->grid().width() == wanted.width && terrain->grid().height() == wanted.height;
}
bool RefineRunner::start(const Model& model, Framebuffer* fb, TerrainScene* terrain) {
    auto quality = quality_for(model);
    grid_mismatch_ = !grid_matches(model, quality, terrain);
    if (grid_mismatch_) {
        // Refused before drawing: the frame keeps what it shows, and the job stays unfinished.
        preview_shown_ = false;
        job_.emplace(model.camera, *scene_, kDefaultPalette, effective_layers(model), quality,
                     model.generation, nullptr);
        job_->cancel();
        job_level_ = model.refine_level;
        outcome_taken_ = false;
        return false;
    }
    // A zoom preview is on screen: refine over it instead of clearing to the ocean.
    quality.preserve_bitmap = quality.preserve_bitmap || preview_shown_;
    preview_shown_ = false;
    job_.emplace(model.camera, *scene_, kDefaultPalette, effective_layers(model), quality,
                 model.generation, terrain);
    job_level_ = model.refine_level;
    outcome_taken_ = false;
    if (quality.terrain && fb != nullptr && preview_enabled_) { // every level: coarse previews too
        if (auto* snapshot =
                zoom_.begin_job(model.camera, model.terrain_style, fb->width(), fb->height()))
            job_->set_snapshot(snapshot);
    }
    return true;
}
void RefineRunner::cancel(const Framebuffer* fb, const Camera& now) {
    if (fb != nullptr && preview_enabled_)
        zoom_.keep_partial(*fb, active(), now);
    if (job_.has_value())
        job_->cancel();
}
std::optional<RefineOutcome> RefineRunner::take_outcome() {
    if (!job_.has_value() || job_->active() || outcome_taken_)
        return std::nullopt;
    outcome_taken_ = true;
    return RefineOutcome{job_->end(), job_->generation(), job_level_, grid_mismatch_};
}
RenderStep RefineRunner::step(Framebuffer& fb, const Model& model, unsigned max_work_units) {
    if (!job_.has_value())
        return {};
    auto& job = *job_;
    const auto result = job.step(fb, model.generation, max_work_units);
    zoom_.after_step(job);
    if (result.band_ready && places_ != nullptr) {
        fb.clip_rows(result.first_row, result.end_row);
        places_->draw(fb, model.camera);
        fb.clip_rows(0, fb.height());
        marked_ = model.camera;
    }
    return result;
}
bool RefineRunner::render_moving(Framebuffer& fb, const Model& model, TerrainScene* terrain) {
    const bool previewed = render_unmarked(fb, model, terrain);
    if (marked_ && !same_projection(*marked_, model.camera))
        marked_.reset();
    if (marked_ && places_ != nullptr)
        places_->draw(fb, model.camera);
    return previewed;
}
bool RefineRunner::render_unmarked(Framebuffer& fb, const Model& model, TerrainScene* terrain) {
    // While the view only zooms about its center, the last finished terrain frame scaled to the new
    // radius, with fresh lines on top, stands in for a render (unless its lines are baked in).
    if (preview_enabled_ && model.stage == QualityStage::Moving) {
        const auto palette = palette_for_style(kDefaultPalette, model.terrain_style);
        if (zoom_.preview(fb, model.camera, model.terrain_style, palette.background,
                          palette.ocean)) {
            if (!zoom_.baked()) {
                auto quality = quality_for(model);
                quality.lines_only = true;
                render_globe(fb, model.camera, *scene_, kDefaultPalette, effective_layers(model),
                             true, quality, terrain);
            }
            preview_shown_ = true;
            return true;
        }
    }
    if (moving_globe_ != nullptr && model.stage == QualityStage::Moving) {
        const auto palette = palette_for_style(kDefaultPalette, model.terrain_style);
        fb.clear(palette.background);
        moving_globe_->draw(fb, model.camera, model.terrain_style, moving_step_);
        auto quality = quality_for(model);
        quality.lines_only = true;
        render_globe(fb, model.camera, *scene_, kDefaultPalette, effective_layers(model), true,
                     quality, terrain);
        preview_shown_ = true;
        return false;
    }
    preview_shown_ = false;
    render_globe(fb, model.camera, *scene_, kDefaultPalette, effective_layers(model), true,
                 quality_for(model), terrain);
    return false;
}
} // namespace globe
