// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// A terrain workspace for the visible blocks only (TerrainScene::create_window) against the
// workspace for the whole grid: every frame a refinement presents must be the same.
#include "check.hpp"
#include "fine_grid.hpp"
#include "globe/embedded_atlas.hpp"
#include "globe/embedded_landclasses.hpp"
#include "globe/raster.hpp"
#include "globe/render.hpp"
#include "globe/terrain.hpp"
#include <cstdio>
#include <random>
#include <vector>
using namespace globe;
namespace {
std::vector<std::vector<Rgb565>> settle(const Camera& camera, const Scene& scene,
                                        TerrainScene& terrain, const RenderQuality& quality) {
    std::vector<std::vector<Rgb565>> frames;
    auto fb = Framebuffer::create(camera.width, camera.height);
    CHECK(fb);
    fb->clear(0x1234);
    fill_disc(*fb, camera.center_x + 3, camera.center_y, camera.radius_px, 0x4321);
    RefinementJob job(camera, scene, kDefaultPalette, Layers{}, quality, 1, &terrain);
    while (job.active())
        if (job.step(*fb, 1, 100000).band_ready)
            frames.emplace_back(fb->data(), fb->data() + fb->byte_size() / sizeof(Rgb565));
    CHECK(job.end() == JobEnd::Finished);
    return frames;
}
} // namespace
int main() {
    const auto classes = LandClasses::decode(kEmbeddedLandclassesData, kEmbeddedLandclassesSize);
    const auto atlas = Atlas::parse(kEmbeddedAtlasData, kEmbeddedAtlasSize);
    const auto scene = atlas ? Scene::create(*atlas) : std::nullopt;
    CHECK(classes && scene);
    if (!classes || !scene)
        return TEST_MAIN_RESULT();
    std::mt19937 random{72};
    const auto uniform = [&](double low, double high) {
        return low + (high - low) * static_cast<double>(random()) / 4294967295.0;
    };
    std::size_t compared = 0;
    // Large cells first: whole blocks reach over the horizon, the date line and the poles.
    for (const std::uint32_t width : {32U, 64U, 320U, 1440U}) {
        const auto bytes = fine_grid(width, width / 2);
        const auto grid = Elevation::parse(bytes.data(), bytes.size());
        CHECK(grid);
        if (!grid)
            continue;
        const std::uint32_t all = width / kWindowBlock * (width / 2 / kWindowBlock);
        auto whole = TerrainScene::create(*grid, &*classes, std::size_t{128} * 1024 * 1024);
        auto window = TerrainScene::create_window(*grid, &*classes, std::min(all, 3000U));
        CHECK(whole && window);
        if (!whole || !window)
            continue;
        // A third of the windows are tiny, so that a block often shows no more than a corner.
        for (int i = 0; i < (width == 1440 ? 40 : 600); ++i) {
            const double lat = i % 10 == 0 ? 90 : i % 10 == 1 ? -90 : uniform(-90, 90);
            const double lon = i % 10 == 2 ? 180 : uniform(-180, 180);
            const auto camera = make_camera({{lat, lon},
                                             uniform(0, 360),
                                             width == 1440 ? uniform(150, 1500) : uniform(20, 900),
                                             i % 3 == 1 ? 9 : 200 - i % 2 * 69,
                                             i % 3 == 1 ? 7 : 150 - i % 2 * 53});
            CHECK(camera);
            const bool fits = window->fit(*camera);
            CHECK(fits);
            if (!fits)
                continue;
            RenderQuality quality{1.5, true, 0,
                                  i % 3 == 0 ? TerrainStyle::Relief : TerrainStyle::Map};
            quality.lines_first = i % 5 != 0;
            quality.preserve_bitmap = i % 4 == 0;
            quality.smooth_terrain = i % 7 != 0;
            quality.focus = {uniform(0, 200), uniform(0, 150)};
            const auto want = settle(*camera, *scene, *whole, quality);
            const auto got = settle(*camera, *scene, *window, quality);
            CHECK(want == got);
            compared += want.size();
        }
        // Too little room is refused, not drawn in part.
        auto small = TerrainScene::create_window(*grid, &*classes, 1);
        const auto camera = make_camera({{0, 0}, 0, 90, 200, 150});
        CHECK(small && camera && !small->fit(*camera) && small->cell_count() == 0);
    }
    std::printf("%zu presented frames compared\n", compared);
    CHECK(compared > 20000);
    return TEST_MAIN_RESULT();
}
