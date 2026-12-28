// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// Cost and appearance of ways to fill the moving globe (#25), one part at a time. Usage:
//   globe-moving-globe-bench PART LOOK RADIUS WIDTHxHEIGHT TEXTURE STEP FRAMES [OUT.ppm]
// PART: clear (background and ocean), lines, gray (TerrainScene::draw_base), cells (forward
// projected texels, TEXTURE wide), sample (MovingGlobe), dots, names, pack32, pack16, build
// (making the texture), refine (a whole settle on the 1 degree grid), refine-over (the same over a
// sampled globe), refine-over-skip (leaving out ocean cells already shown), all, picture-lines,
// picture-gray, picture-cells, picture-sample. Prints the median time and a checksum of the last
// frame. FRAMES views turn around the globe, so a count from an instruction profiler divides by
// FRAMES. Host figures only; nothing is presented.
#include "cli.hpp"
#include "clock.hpp"
#include "globe/embedded_atlas.hpp"
#include "globe/embedded_elevation.hpp"
#include "globe/embedded_landclasses.hpp"
#include "globe/embedded_places.hpp"
#include "globe/label_layout.hpp"
#include "globe/moving_globe.hpp"
#include "globe/places.hpp"
#include "globe/raster.hpp"
#include "globe/render.hpp"
#include "globe/terrain.hpp"
#include "pixel_format.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
using namespace globe;
namespace {
// Flat texels as forward-projected quads: shared corners projected once, clipped at the horizon.
struct Cells {
    std::uint32_t w, h;
    std::vector<Vec3> world, seen;
    explicit Cells(const MovingGlobe& t) : w(t.width()), h(t.height()) {
        for (std::uint32_t y = 0; y <= h; ++y)
            for (std::uint32_t x = 0; x <= w; ++x)
                world.push_back(to_unit_vector({-90 + 180.0 * y / h, -180 + 360.0 * x / w}));
        seen.resize(world.size());
    }
    void draw(Framebuffer& fb, const Camera& camera, const MovingGlobe& t, TerrainStyle style) {
        for (std::size_t i = 0; i < world.size(); ++i) {
            const auto v = to_camera_space(camera, world[i]);
            const auto p = to_screen(camera, v);
            seen[i] = {p.x, p.y, v.z};
        }
        for (std::uint32_t y = 0; y < h; ++y)
            for (std::uint32_t x = 0; x < w; ++x) {
                const auto color = t.texel(style, x, y);
                if (style == TerrainStyle::Map && color == kMapOcean)
                    continue; // the cleared disc already shows it
                const auto a = static_cast<std::size_t>(y) * (w + 1) + x;
                const Vec3 in[] = {seen[a], seen[a + 1], seen[a + w + 2], seen[a + w + 1]};
                Vec3 out[8];
                int n = 0;
                auto last = in[3];
                for (const auto now : in) {
                    if ((last.z >= 0) != (now.z >= 0))
                        out[n++] = last + (now - last) * (last.z / (last.z - now.z));
                    if (now.z >= 0)
                        out[n++] = now;
                    last = now;
                }
                fill(fb, out, n, color);
            }
    }
    static void fill(Framebuffer& fb, const Vec3* p, int count, Rgb565 color) {
        if (count < 3)
            return;
        double low = p[0].y, high = low;
        for (int i = 1; i < count; ++i) {
            low = std::min(low, p[i].y);
            high = std::max(high, p[i].y);
        }
        const int first = std::max(0, static_cast<int>(std::ceil(low - 0.5)));
        const int end = std::min(fb.height(), static_cast<int>(std::ceil(high - 0.5)));
        for (int y = first; y < end; ++y) {
            const double cy = y + 0.5;
            double left = 1e9, right = -1e9;
            for (int i = 0, j = count - 1; i < count; j = i++)
                if ((p[j].y <= cy) != (p[i].y <= cy)) {
                    const double x = p[j].x + (cy - p[j].y) * (p[i].x - p[j].x) / (p[i].y - p[j].y);
                    left = std::min(left, x);
                    right = std::max(right, x);
                }
            if (left > right)
                continue;
            const int x0 = std::max(0, static_cast<int>(std::ceil(left - 0.5)));
            const int x1 = std::min(fb.width(), static_cast<int>(std::ceil(right - 0.5))) - 1;
            if (x0 <= x1)
                fb.fill_span(y, x0, x1, color);
        }
    }
};
std::optional<LabelMetrics> measure(void*, std::string_view text, LabelRole) {
    return LabelMetrics{0, static_cast<int>(text.size()) * 7, 10, 3};
}
} // namespace
// Named so that a profiler can count this and nothing else.
extern "C" __attribute__((noinline)) void bench_part(void (*run)(void*), void* context) {
    run(context);
}
int main(int argc, char** argv) {
    int width = 0, height = 0, radius = 0, texture = 0, step = 0, frames = 0;
    if (argc < 8 || !parse_int_arg(argv[3], 1, 100000, radius) ||
        !parse_size_arg(argv[4], kMaxViewportDimension, width, height) ||
        !parse_int_arg(argv[5], 0, 360, texture) || !parse_int_arg(argv[6], 0, 16, step) ||
        !parse_int_arg(argv[7], 1, 1000000, frames)) {
        std::fprintf(stderr, "usage: PART map|relief RADIUS WxH TEXTURE STEP FRAMES [OUT.ppm]\n");
        return 2;
    }
    const std::string part = argv[1];
    const auto style = std::strcmp(argv[2], "map") == 0 ? TerrainStyle::Map : TerrainStyle::Relief;
    const auto columns = static_cast<std::uint32_t>(texture);
    const auto elevation = Elevation::parse(kEmbeddedElevationData, kEmbeddedElevationSize);
    const auto classes = LandClasses::decode(kEmbeddedLandclassesData, kEmbeddedLandclassesSize);
    const auto atlas = Atlas::parse(kEmbeddedAtlasData, kEmbeddedAtlasSize);
    const auto places = Places::parse(kEmbeddedPlacesData, kEmbeddedPlacesSize);
    if (!elevation || !classes || !atlas || !places)
        return 1;
    const auto scene = Scene::create(*atlas);
    auto terrain = TerrainScene::create(*elevation, &*classes);
    auto fb = Framebuffer::create(width, height);
    auto moving = MovingGlobe::create(*elevation, &*classes, columns, columns / 2);
    if (!scene || !terrain || !fb || !moving)
        return 1;
    Cells cells(*moving);
    const auto labels = places->label_candidates();
    std::vector<LabelCandidate> candidates;
    candidates.reserve(kMaxLabelCandidates);
    std::vector<PlacedLabel> placed(kMaxPlacedLabels);
    std::vector<std::uint8_t> packed(static_cast<std::size_t>(width) * height * 4);
    const PixelFormat deep{32, 0xFF0000U, 0xFF00U, 0xFFU, false};
    const PixelFormat thousands{16, 0x7C00U, 0x3E0U, 0x1FU, true};
    const auto palette = palette_for_style(kDefaultPalette, style);
    std::vector<double> times;
    double longest = 0; // one step of a settle
    for (int i = 0; i < frames; ++i) {
        const double lat = frames == 1 ? 30 : 50 * std::sin(i * 0.9), lon = 10 + 360.0 * i / frames;
        const auto camera =
            make_camera({{lat, lon}, 0, static_cast<double>(radius), width, height});
        if (!camera)
            return 1;
        auto layers = Layers{};
        layers.graticule = false; // as during a drag
        RenderQuality over;
        over.terrain_style = style;
        over.lines_only = true;
        const auto ground = [&] {
            fb->clear(palette.background);
            fill_disc(*fb, camera->center_x, camera->center_y, radius, palette.ocean);
        };
        const auto lines = [&] {
            render_globe(*fb, *camera, *scene, kDefaultPalette, layers, true, over);
        };
        const auto settle = [&](bool keep, bool skip = false) {
            RenderQuality q{1.5, true, 0, style};
            q.lines_first = true;
            q.preserve_bitmap = keep;
            q.skip_shown_ocean = skip;
            q.focus = {camera->center_x, camera->center_y};
            RefinementJob job(*camera, *scene, kDefaultPalette, Layers{}, q, 1, &*terrain);
            while (job.active()) {
                const auto begin = monotonic_ns();
                job.step(*fb, 1);
                longest = std::max(longest, static_cast<double>(monotonic_ns() - begin) / 1e6);
            }
        };
        const auto dots = [&](bool names) {
            const auto limit = max_place_tier(*camera);
            for (std::uint32_t k = 0; !names && k < places->count(); ++k) {
                if (places->tier(k) > limit)
                    continue;
                const auto v = to_camera_space(*camera, labels[k].anchor);
                if (v.z < 0)
                    continue;
                const auto p = to_screen(*camera, v);
                const int x = static_cast<int>(std::floor(p.x + 0.5)),
                          y = static_cast<int>(std::floor(p.y + 0.5));
                for (int r = -2; r <= 2; ++r)
                    fb->fill_span(y + r, x - 2, x + 2, 0);
                for (int r = -1; r <= 1; ++r)
                    fb->fill_span(y + r, x - 1, x + 1, 0xffff);
            }
            if (names) {
                select_place_labels(*places, labels, *camera, candidates, 0, kLastPlaceTier);
                place_labels(*camera, candidates, measure, nullptr, placed);
            }
        };
        auto work = [&] {
            if (part == "clear")
                ground();
            else if (part == "lines")
                lines();
            else if (part == "gray")
                terrain->draw_base(*fb, *camera);
            else if (part == "cells")
                cells.draw(*fb, *camera, *moving, style);
            else if (part == "sample")
                moving->draw(*fb, *camera, style, step);
            else if (part == "dots" || part == "names")
                dots(part == "names");
            else if (part == "pack32")
                convert_pixels(*fb, deep, packed.data(), static_cast<std::size_t>(width) * 4);
            else if (part == "pack16")
                convert_pixels(*fb, thousands, packed.data(), static_cast<std::size_t>(width) * 2);
            else if (part == "build")
                moving = MovingGlobe::create(*elevation, &*classes, columns, columns / 2);
            else if (part == "refine" || part == "refine-over" || part == "refine-over-skip")
                settle(part != "refine", part == "refine-over-skip");
            else {
                ground();
                if (part == "picture-gray")
                    terrain->draw_base(*fb, *camera);
                else if (part == "picture-cells")
                    cells.draw(*fb, *camera, *moving, style);
                else if (part == "picture-sample")
                    moving->draw(*fb, *camera, style, step);
                if (part == "picture-settled")
                    settle(false);
                else
                    lines();
            }
        };
        if (part == "gray" || part == "cells" || part == "sample" || part == "refine")
            ground();
        if (part == "refine-over" || part == "refine-over-skip") {
            ground();
            moving->draw(*fb, *camera, style, step);
            lines();
        }
        const auto start = monotonic_ns();
        bench_part([](void* w) { (*static_cast<decltype(work)*>(w))(); }, &work);
        times.push_back(static_cast<double>(monotonic_ns() - start) / 1e6);
    }
    std::sort(times.begin(), times.end());
    std::uint64_t hash = 14695981039346656037ULL;
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
            hash = (hash ^ fb->pixel(x, y)) * 1099511628211ULL;
    std::printf("%s %s r%d %s texture %d step %d: median %.4f ms, max %.4f ms, frame %016llx, "
                "texture bytes %zu, longest settle step %.4f ms\n",
                part.c_str(), argv[2], radius, argv[4], texture, step, times[times.size() / 2],
                times.back(), static_cast<unsigned long long>(hash), moving->bytes(), longest);
    if (argc > 8) {
        auto* out = std::fopen(argv[8], "wb");
        if (!out)
            return 1;
        std::fprintf(out, "P6\n%d %d\n255\n", width, height);
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x) {
                const auto p = fb->pixel(x, y);
                std::fputc((p >> 11) * 255 / 31, out);
                std::fputc(((p >> 5) & 63) * 255 / 63, out);
                std::fputc((p & 31) * 255 / 31, out);
            }
        std::fclose(out);
    }
}
