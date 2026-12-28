// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// What both front ends do around a RefinementJob, in one place: start it for the model (over a
// zoom preview if one is on screen), cancel it when input arrives (keeping the half-refined frame
// as a preview source if nothing better exists), step it, draw the city markers after each finished
// band, and render the moving frame (a zoom preview or plain vectors). The front ends keep the
// event loop, the wake timers and getting pixels onto the screen.
#pragma once
#include "globe/app.hpp"
#include "globe/framebuffer.hpp"
#include "globe/moving_globe.hpp"
#include "globe/places.hpp"
#include "globe/render.hpp"
#include "globe/zoom.hpp"
#include <optional>
namespace globe {
// How the runner's job ended. generation and level are the job's own (the model's when start() was
// called), never the model's current state, so update() can reject a stale outcome.
struct RefineOutcome {
    JobEnd end = JobEnd::Aborted;
    std::uint64_t generation = 0;
    unsigned level = 0;
    // Aborted before drawing anything: the terrain passed to start() did not have the dimensions
    // the model registered for the job's level (#266). A level with nothing registered takes no
    // terrain. Only dimensions are compared, not the pack's contents.
    bool grid_mismatch = false;
    bool finished() const { return end == JobEnd::Finished; }
};
class RefineRunner {
  public:
    // The scene must outlive the runner; bind it before the first use (or construct with it).
    RefineRunner() = default;
    explicit RefineRunner(const Scene& scene) : scene_(&scene) {}
    void set_scene(const Scene& scene) { scene_ = &scene; }
    // City markers drawn after each finished band; null (the default) draws none.
    void set_places(const PlaceScene* places) { places_ = places; }
    void enable_preview(bool on) { preview_enabled_ = on; }
    // Experiment (#25): a colored globe under the moving lines, one sample per step x step pixels.
    // Null (the default) keeps plain vectors, the owner's choice of 2026-11-02. A zoom preview
    // still comes first. The refinement that follows starts over the colored frame.
    void set_moving_globe(const MovingGlobe* globe, int step) {
        moving_globe_ = globe;
        moving_step_ = step;
    }

    // The model asked for a refinement (Effects::refine): build its job. `fb` is the frame it will
    // paint into; `terrain` the elevation pack the model registered for the job's level, or null if
    // it registered none. A terrain whose dimensions differ from the registered grid ends the job
    // at once with a grid_mismatch outcome, and start() returns false. The refused job is already
    // inactive, so a caller that polls only while active() never sees that outcome: count or
    // report the refusal from this return value.
    bool start(const Model& model, Framebuffer* fb, TerrainScene* terrain);
    // Input changed the model's generation: stop the job. `fb` holds the frame shown so far and
    // `now` is the model's camera after the input.
    void cancel(const Framebuffer* fb, const Camera& now);
    bool active() const { return job_.has_value() && job_->active(); }
    // True while the job runs or after it gave up: its frame is unfinished and must not count as
    // settled (#314). Pass this, not active(), to frame_settled().
    bool unfinished() const { return job_.has_value() && job_->end() != JobEnd::Finished; }
    const RefinementJob* job() const { return job_.has_value() ? &*job_ : nullptr; }
    // Once per job, after it stops: how it ended. Empty while it runs, with no job, or once taken.
    // Send RefinementFinished only for a finished() outcome, built from the outcome itself.
    std::optional<RefineOutcome> take_outcome();

    // One bounded continuation. City markers are drawn after a band is ready, before the caller
    // shows it. Call only while active().
    RenderStep step(Framebuffer& fb, const Model& model, unsigned max_work_units = 64);

    // Renders the frame for a model that is moving. Returns true if a zoom preview was used.
    bool render_moving(Framebuffer& fb, const Model& model, TerrainScene* terrain);

    const ZoomPreview& zoom() const { return zoom_; }

  private:
    // The moving frame without city markers; see render_moving().
    bool render_unmarked(Framebuffer& fb, const Model& model, TerrainScene* terrain);
    const Scene* scene_ = nullptr;
    const PlaceScene* places_ = nullptr;
    const MovingGlobe* moving_globe_ = nullptr;
    int moving_step_ = 1;
    std::optional<RefinementJob> job_;
    unsigned job_level_ = 0;     // the model's refine_level when the job started
    bool outcome_taken_ = false; // take_outcome() already reported the job's end
    bool grid_mismatch_ = false; // start() refused the job's terrain (its dimensions)
    ZoomPreview zoom_;
    bool preview_enabled_ = true;
    // The view the city markers were last drawn for. A moving frame of the same view (the graticule
    // or the look changed) shows them too, so they do not blink; one of another view does not.
    std::optional<Camera> marked_;
    bool preview_shown_ = false; // fb holds a zoom preview or a colored globe, not a cleared one
};
} // namespace globe
