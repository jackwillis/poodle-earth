// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// Settling over an existing picture while leaving out ocean cells whose pixels already show ocean
// (RenderQuality::skip_shown_ocean): every frame the job presents must equal the one the full job
// presents, not only the last, whatever was on screen before.
#include "check.hpp"
#include "globe/app.hpp"
#include "globe/embedded_atlas.hpp"
#include "globe/embedded_elevation.hpp"
#include "globe/embedded_landclasses.hpp"
#include "globe/moving_globe.hpp"
#include "globe/raster.hpp"
#include "globe/render.hpp"
#include "globe/terrain.hpp"
#include <algorithm>
#include <cstring>
#include <random>
#include <vector>
using namespace globe;
namespace {
enum class Under : std::uint8_t { sampled, lines, older_view, noise, all_ocean };
struct Run {
    std::vector<std::vector<Rgb565>> frames; // as presented
    std::vector<Rgb565> kept;                // the terrain kept for the zoom preview
    std::size_t slices = 0;
};
std::vector<Rgb565> pixels(const Framebuffer& fb) {
    return {fb.data(), fb.data() + fb.byte_size() / sizeof(Rgb565)};
}
Run settle(Framebuffer fb, const Camera& camera, const Scene& scene, TerrainScene& terrain,
           Layers layers, RenderQuality quality, unsigned budget) {
    Run run;
    auto kept = Framebuffer::create(fb.width(), fb.height());
    CHECK(kept);
    RefinementJob job(camera, scene, kDefaultPalette, layers, quality, 1, &terrain);
    job.set_snapshot(&*kept);
    while (job.active())
        if (job.step(fb, 1, budget).band_ready)
            run.frames.push_back(pixels(fb));
    CHECK(job.end() == JobEnd::Finished);
    run.kept = pixels(*kept);
    run.slices = job.stats().terrain_slices;
    return run;
}
} // namespace
int main() {
    const auto elevation = Elevation::parse(kEmbeddedElevationData, kEmbeddedElevationSize);
    const auto classes = LandClasses::decode(kEmbeddedLandclassesData, kEmbeddedLandclassesSize);
    const auto atlas = Atlas::parse(kEmbeddedAtlasData, kEmbeddedAtlasSize);
    const auto scene = atlas ? Scene::create(*atlas) : std::nullopt;
    CHECK(elevation && classes && scene);
    if (!elevation || !classes || !scene)
        return TEST_MAIN_RESULT();
    auto terrain = TerrainScene::create(*elevation, &*classes);
    const auto moving = MovingGlobe::create(*elevation, &*classes, 180, 90);
    CHECK(terrain && moving);
    if (!terrain || !moving)
        return TEST_MAIN_RESULT();
    std::mt19937 random{25};
    const auto uniform = [&](double low, double high) {
        return low + (high - low) * static_cast<double>(random()) / 4294967295.0;
    };
    std::size_t full_slices = 0, skipped_slices = 0, frames = 0;
    for (int i = 0; i < 300; ++i) {
        const int width = i % 2 == 0 ? 240 : 161, height = i % 2 == 0 ? 180 : 120;
        const auto camera = make_camera({{uniform(-90, 90), uniform(-180, 180)},
                                         uniform(0, 360),
                                         uniform(20, 500),
                                         width,
                                         height});
        CHECK(camera);
        if (!camera)
            continue;
        const auto under = static_cast<Under>(i % 5);
        const auto palette = palette_for_style(kDefaultPalette, TerrainStyle::Map);
        auto fb = Framebuffer::create(width, height);
        CHECK(fb);
        fb->clear(palette.background);
        fill_disc(*fb, camera->center_x, camera->center_y, camera->radius_px, palette.ocean);
        Layers layers;
        layers.graticule = i % 3 != 0;
        layers.borders = i % 4 != 0;
        RenderQuality lines;
        lines.terrain_style = TerrainStyle::Map;
        lines.lines_only = true;
        switch (under) {
        case Under::sampled:
            moving->draw(*fb, *camera, TerrainStyle::Map, 1 + i % 4);
            [[fallthrough]];
        case Under::lines:
            render_globe(*fb, *camera, *scene, kDefaultPalette, layers, true, lines);
            break;
        case Under::older_view: {
            const auto other = make_camera({{uniform(-90, 90), uniform(-180, 180)},
                                            0,
                                            camera->radius_px * uniform(0.7, 1.4),
                                            width,
                                            height});
            CHECK(other);
            fb->clear(palette.background);
            moving->draw(*fb, *other, TerrainStyle::Map, 2);
            break;
        }
        case Under::noise:
            for (int y = 0; y < height; ++y)
                for (int x = 0; x < width; ++x)
                    if (random() % 40 == 0)
                        fb->fill_span(y, x, x, static_cast<Rgb565>(random()));
            break;
        case Under::all_ocean: // outside the disc too: that must still be restored
            fb->clear(kMapOcean);
            break;
        }
        RenderQuality quality{1.5, true, 0, TerrainStyle::Map};
        quality.lines_first = i % 11 != 0; // without a layer the lines go on last
        quality.preserve_bitmap = true;
        quality.focus = {uniform(0, width), uniform(0, height)};
        if (i % 7 == 0)
            quality.line_list_limit = 8; // the row-scanning composite
        const auto copy = [&] {
            auto same = Framebuffer::create(width, height);
            CHECK(same);
            std::memcpy(same->data(), fb->data(), fb->byte_size());
            return std::move(*same);
        };
        const unsigned budget = i % 3 == 0 ? 64 : 5000;
        const auto full = settle(copy(), *camera, *scene, *terrain, layers, quality, budget);
        quality.skip_shown_ocean = true;
        const auto less = settle(copy(), *camera, *scene, *terrain, layers, quality, budget);
        CHECK(full.frames == less.frames);
        CHECK(full.kept == less.kept);
        full_slices += full.slices;
        skipped_slices += less.slices;
        frames += full.frames.size();
        // Neither may depend on what was there before.
        RenderQuality clean = quality;
        clean.preserve_bitmap = false;
        const auto fresh = settle(copy(), *camera, *scene, *terrain, layers, clean, budget);
        CHECK(fresh.frames.back() == less.frames.back());
        // In the look whose sea is not flat, nothing may be left out.
        if (i % 25 == 0) {
            quality.terrain_style = TerrainStyle::Relief;
            quality.skip_shown_ocean = false;
            const auto a = settle(copy(), *camera, *scene, *terrain, layers, quality, budget);
            quality.skip_shown_ocean = true;
            const auto b = settle(copy(), *camera, *scene, *terrain, layers, quality, budget);
            CHECK(a.slices == b.slices && a.frames == b.frames);
        }
    }
    std::printf("%zu presented frames, cell slices %zu -> %zu\n", frames, full_slices,
                skipped_slices);
    CHECK(skipped_slices * 10 < full_slices * 9);
    return TEST_MAIN_RESULT();
}
