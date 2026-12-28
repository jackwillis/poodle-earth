// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// Memory and time for settling a finer elevation grid with a workspace for the whole grid or for
// the visible blocks only (#72). Made-up heights. Usage:
//   globe-terrain-window-bench GRID_WIDTH whole|window RADIUS WIDTHxHEIGHT VIEWS [BLOCKS]
#include "cli.hpp"
#include "clock.hpp"
#include "fine_grid.hpp"
#include "globe/embedded_atlas.hpp"
#include "globe/embedded_landclasses.hpp"
#include "globe/render.hpp"
#include "globe/terrain.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
using namespace globe;
extern "C" __attribute__((noinline)) void bench_part(void (*run)(void*), void* context) {
    run(context);
}
int main(int argc, char** argv) {
    int columns = 0, radius = 0, width = 0, height = 0, views = 0, blocks = 3000;
    if (argc < 6 || !parse_int_arg(argv[1], 32, 5760, columns) || columns % 32 != 0 ||
        !parse_int_arg(argv[3], 1, 100000, radius) ||
        !parse_size_arg(argv[4], kMaxViewportDimension, width, height) ||
        !parse_int_arg(argv[5], 1, 100000, views) ||
        (argc > 6 && !parse_int_arg(argv[6], 1, 60000, blocks))) {
        std::fprintf(stderr, "usage: GRID_WIDTH whole|window RADIUS WxH VIEWS [BLOCKS]\n");
        return 2;
    }
    const bool window = std::string(argv[2]) == "window";
    const auto bytes =
        fine_grid(static_cast<std::uint32_t>(columns), static_cast<std::uint32_t>(columns) / 2);
    const auto grid = Elevation::parse(bytes.data(), bytes.size());
    const auto classes = LandClasses::decode(kEmbeddedLandclassesData, kEmbeddedLandclassesSize);
    const auto atlas = Atlas::parse(kEmbeddedAtlasData, kEmbeddedAtlasSize);
    const auto scene = atlas ? Scene::create(*atlas) : std::nullopt;
    if (!grid || !classes || !scene)
        return 1;
    auto terrain =
        window ? TerrainScene::create_window(*grid, &*classes, static_cast<std::uint32_t>(blocks))
               : TerrainScene::create(*grid, &*classes, ~std::size_t{0});
    auto fb = Framebuffer::create(width, height);
    if (!terrain || !fb) {
        std::fprintf(stderr, "no workspace\n");
        return 1;
    }
    std::vector<double> total, prepare;
    std::uint64_t hash = 14695981039346656037ULL;
    std::uint32_t most = 0, most_below_60 = 0;
    for (int i = 0; i < views; ++i) {
        // Every latitude, the poles included.
        const double lat = views == 1 ? 0 : -90 + 180.0 * i / (views - 1);
        const auto camera = make_camera(
            {{lat, std::fmod(i * 47.0, 360) - 180}, 0, static_cast<double>(radius), width, height});
        if (!camera)
            return 1;
        bool fits = true;
        std::uint64_t fitted = 0;
        auto work = [&] {
            fits = terrain->fit(*camera);
            fitted = monotonic_ns();
            if (!fits)
                return;
            RenderQuality q{1.5, true, 0, TerrainStyle::Relief};
            q.lines_first = true;
            q.focus = {camera->center_x, camera->center_y};
            RefinementJob job(*camera, *scene, kDefaultPalette, Layers{}, q, 1, &*terrain);
            while (job.active())
                job.step(*fb, 1);
        };
        const auto start = monotonic_ns();
        bench_part([](void* w) { (*static_cast<decltype(work)*>(w))(); }, &work);
        if (!fits) {
            std::printf("does not fit in %d blocks\n", blocks);
            return 0;
        }
        most = std::max(most, terrain->window_blocks());
        if (std::fabs(lat) <= 60)
            most_below_60 = std::max(most_below_60, terrain->window_blocks());
        total.push_back(static_cast<double>(monotonic_ns() - start) / 1e6);
        prepare.push_back(static_cast<double>(fitted - start) / 1e6);
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x)
                hash = (hash ^ fb->pixel(x, y)) * 1099511628211ULL;
    }
    std::sort(total.begin(), total.end());
    std::sort(prepare.begin(), prepare.end());
    const std::size_t memory =
        window ? TerrainScene::window_bytes(*grid, most) : TerrainScene::required_bytes(*grid);
    std::printf(
        "%d %s r%d %s: settle median %.2f max %.2f ms, choosing blocks median %.2f max %.2f ms, "
        "most blocks %u (%u within 60 degrees of the equator), workspace %zu bytes, frames "
        "%016llx\n",
        columns, argv[2], radius, argv[4], total[total.size() / 2], total.back(),
        prepare[prepare.size() / 2], prepare.back(), most, most_below_60, memory,
        static_cast<unsigned long long>(hash));
}
