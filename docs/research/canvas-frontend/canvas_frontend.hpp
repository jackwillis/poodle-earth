// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// Research experiment (#178), not a product: the smallest front end a browser canvas needs. It has
// no clock, wait or callback. The host sends input with message(), calls turn(now) from its frame
// callback, and copies pixels().
#pragma once
#include "elevation_packs.hpp"
#include "globe/app.hpp"
#include "globe/overlays.hpp"
#include "globe/refine_runner.hpp"
#include "globe/shown_frame.hpp"
#include "pixel_format.hpp"
#include "retained_frame.hpp"
#include <vector>
namespace globe {
class CanvasFrontend {
  public:
    CanvasFrontend(const Scene& scene, ElevationPacks& packs, Overlays& overlays, int w, int h)
        : model_(initial_model(w, h)), packs_(packs), overlays_(overlays), runner_(scene) {
        packs_.register_levels(model_);
        make_surface(w, h);
        redraw_ = true;
    }
    // --- what the page needs ---
    bool resize(int w, int h, std::uint64_t now) {
        if (w == model_.camera.width && h == model_.camera.height)
            return true;
        if (!make_surface(w, h))
            return false; // the accepted view stays
        message(Resize{w, h}, now);
        return true;
    }
    void message(const Msg& msg, std::uint64_t now) {
        const bool was_held = presentation_held(model_);
        const Effects fx = update(model_, msg);
        if (fx.cancel_refinement)
            runner_.cancel(&*fb_, model_.camera);
        if (fx.refine) {
            if (!presentation_held(model_))
                ahead_ = false;
            runner_.start(model_, &*fb_, packs_.for_model(model_));
        }
        redraw_ |= fx.redraw;
        if (fx.recompose)
            reshow();
        if (std::holds_alternative<PointerUp>(msg) &&
            retained_publish_on_release(was_held, model_.stage == QualityStage::Moving, ahead_,
                                        redraw_, true))
            show();
        if (fx.pick) {
            const auto got = overlays_.click(model_.camera, fx.pick_at, model_.selection);
            if (got.picked)
                message(PickResolved{*got.picked}, now);
        }
        if (fx.redraw && model_.stage_needs_time)
            message(Tick{now}, now);
        else if (fx.wake_after_ms != 0)
            wake_ = now + fx.wake_after_ms;
    }
    // One frame callback. Returns how long the page may sleep: 0 = call again next frame,
    // kIdle = nothing to do until input.
    static constexpr std::uint64_t kIdle = ~0ULL;
    std::uint64_t turn(std::uint64_t now, unsigned steps) {
        if (wake_ != 0 && now >= wake_) {
            wake_ = 0;
            message(Tick{now}, now);
        }
        if (redraw_) {
            runner_.render_moving(*fb_, model_, packs_.for_model(model_));
            redraw_ = false;
            show();
        }
        for (; steps != 0 && runner_.active(); --steps)
            ahead_ |= runner_.step(*fb_, model_).band_ready;
        if (const auto done = runner_.take_outcome(); done && done->finished()) {
            ahead_ = true;
            message(RefinementFinished{done->generation, done->level}, now);
        }
        if (ahead_ && !redraw_ && !presentation_held(model_))
            show();
        if (redraw_ || runner_.active())
            return 0;
        return wake_ == 0 ? kIdle : (wake_ > now ? wake_ - now : 0);
    }
    const std::vector<std::uint8_t>& pixels() const { return rgba_; }
    const Model& model() const { return model_; }
    unsigned shows = 0;

  private:
    bool make_surface(int w, int h) {
        auto fb = Framebuffer::create(w, h);
        if (!fb)
            return false;
        runner_.cancel(nullptr, model_.camera);
        fb_.emplace(std::move(*fb));
        rgba_.assign(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4, 0);
        return true;
    }
    void reshow() {
        const auto what = retained_reshow(presentation_held(model_), redraw_);
        if (what == RetainedReshow::Defer)
            ahead_ = true;
        else if (what == RetainedReshow::Convert)
            show();
    }
    void show() {
        const auto& shown = shown_.begin(overlays_, *fb_, model_.camera, 0,
                                         frame_settled(model_, runner_.unfinished()),
                                         bar_progress(model_, runner_.job()), model_.selection);
        // ImageData is R,G,B,A bytes. The converter writes padding as zero, so alpha is ours to
        // set.
        convert_pixels(shown, {32, 0xff, 0xff00, 0xff0000, false}, rgba_.data(),
                       static_cast<std::size_t>(shown.width()) * 4);
        for (std::size_t i = 3; i < rgba_.size(); i += 4)
            rgba_[i] = 255;
        shown_.end();
        ahead_ = false;
        ++shows;
    }
    Model model_;
    ElevationPacks& packs_;
    Overlays& overlays_;
    RefineRunner runner_;
    ShownFrame shown_;
    std::optional<Framebuffer> fb_;
    std::vector<std::uint8_t> rgba_;
    std::uint64_t wake_ = 0;
    bool redraw_ = false, ahead_ = false;
};
} // namespace globe
