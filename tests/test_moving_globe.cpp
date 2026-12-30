// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// The colored moving globe (#25) against a slow, independent inverse projection in double
// precision, and against the settled frame, which it must never change.
#include "check.hpp"
#include "globe/app.hpp"
#include "globe/embedded_atlas.hpp"
#include "globe/embedded_elevation.hpp"
#include "globe/embedded_landclasses.hpp"
#include "globe/moving_globe.hpp"
#include "globe/raster.hpp"
#include "globe/refine_runner.hpp"
#include "globe/terrain.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <random>
using namespace globe;
namespace {
bool same_pixels(const Framebuffer& a, const Framebuffer& b) {
    return std::memcmp(a.data(), b.data(), a.byte_size()) == 0;
}
Rgb565 texel_at(const MovingGlobe& globe, TerrainStyle style, Vec3 world) {
    // Block centers just past the rim are off the sphere: latitude from y alone, clamped, as the
    // drawing defines it. On the sphere this is from_unit_vector.
    const double lat = std::asin(std::clamp(world.y, -1.0, 1.0)) * kRadToDeg;
    const double lon = std::atan2(world.x, world.z) * kRadToDeg;
    const auto x =
        std::min(globe.width() - 1, static_cast<std::uint32_t>((lon + 180) / 360 * globe.width()));
    const auto y =
        std::min(globe.height() - 1, static_cast<std::uint32_t>((lat + 90) / 180 * globe.height()));
    return globe.texel(style, x, y);
}
// Every pixel of the disc has the texel under its block's center, give or take `slack` degrees; the
// rest of the frame is untouched. Returns the share of disc pixels that match with no slack.
double check_against_oracle(const MovingGlobe& globe, const Camera& camera, TerrainStyle style,
                            int step) {
    constexpr Rgb565 kOutside = 0x1234;
    auto fb = Framebuffer::create(camera.width, camera.height);
    auto disc = Framebuffer::create(camera.width, camera.height);
    CHECK(fb && disc);
    fb->clear(kOutside);
    disc->clear(0);
    fill_disc(*disc, camera.center_x, camera.center_y, camera.radius_px, 1);
    globe.draw(*fb, camera, style, step);
    long inside = 0, exact = 0, wrong = 0, spilled = 0;
    for (int y = 0; y < camera.height; ++y)
        for (int x = 0; x < camera.width; ++x) {
            if (disc->pixel(x, y) == 0) {
                spilled += fb->pixel(x, y) != kOutside;
                continue;
            }
            ++inside;
            const double u = (x / step * step + step * 0.5 - camera.center_x) / camera.radius_px;
            const double v = (camera.center_y - (y / step * step + step * 0.5)) / camera.radius_px;
            const double r2 = u * u + v * v;
            const double z = std::sqrt(std::max(0.0, 1 - r2));
            const auto world = camera.right * u + camera.up * v + camera.forward * z;
            const auto got = fb->pixel(x, y);
            if (got == texel_at(globe, style, world)) {
                ++exact;
                continue;
            }
            // Beside a texel's edge a rounded position may fall on the other side. The depth table
            // is coarsest at the rim, where a texel is a pixel or two wide, and the latitude table
            // at the poles.
            const double slack = (r2 > 0.98                    ? 1.2
                                  : std::fabs(world.y) > 0.999 ? 0.5
                                                               : 0.12) *
                                 kDegToRad;
            bool near = false;
            for (int k = 0; k < 16 && !near; ++k) {
                const double a = k * kPi / 8;
                const auto up = std::fabs(world.y) < 0.9 ? Vec3{0, 1, 0} : Vec3{1, 0, 0};
                const auto e = normalized(cross(up, world)), n = normalized(cross(world, e));
                for (const double part : {0.33, 0.66, 1.0})
                    near = near || got == texel_at(globe, style,
                                                   world + (e * std::cos(a) + n * std::sin(a)) *
                                                               (slack * part));
            }
            wrong += !near;
        }
    CHECK(spilled == 0L);
    CHECK(wrong == 0L);
    return static_cast<double>(exact) / static_cast<double>(std::max(1L, inside));
}
} // namespace
int main() {
    const auto elevation = Elevation::parse(kEmbeddedElevationData, kEmbeddedElevationSize);
    const auto classes = LandClasses::decode(kEmbeddedLandclassesData, kEmbeddedLandclassesSize);
    CHECK(elevation && classes);
    CHECK(!MovingGlobe::create(*elevation, &*classes, 100, 90)); // does not divide 360
    CHECK(!MovingGlobe::create(*elevation, &*classes, 0, 0));
    // At one texel per cell the texture is the settled palette, cell by cell.
    const auto fine = MovingGlobe::create(*elevation, &*classes, 360, 180);
    CHECK(fine);
    for (std::uint32_t y = 0; y < 180; ++y)
        for (std::uint32_t x = 0; x < 360; ++x) {
            const double lat = -89.5 + y, lon = -179.5 + x;
            const auto meters = elevation->meters(x, y);
            const bool ice = meters >= 0 && lat < -60;
            CHECK(fine->texel(TerrainStyle::Map, x, y) ==
                  (ice ? Rgb565{0xffff} : landclass_color(meters, classes->at(lat, lon))));
            CHECK(fine->texel(TerrainStyle::Relief, x, y) ==
                  terrain_color(meters, lat, TerrainStyle::Relief));
        }
    // A coarser texel takes the side of the shore with more cells, and only that side's colors.
    const auto quarter = MovingGlobe::create(*elevation, &*classes, 90, 45);
    CHECK(quarter);
    int mixed = 0;
    for (std::uint32_t y = 0; y < 45; ++y)
        for (std::uint32_t x = 0; x < 90; ++x) {
            int land = 0;
            for (std::uint32_t cell = 0; cell < 16; ++cell)
                land += elevation->meters(x * 4 + cell % 4, y * 4 + cell / 4) >= 0;
            mixed += land != 0 && land != 16;
            // Every water cell of the Map look has the one ocean color.
            CHECK((quarter->texel(TerrainStyle::Map, x, y) == kMapOcean) == (land < 8));
        }
    CHECK(mixed > 100);
    std::mt19937 random(20261227);
    std::uniform_real_distribution<double> unit(0, 1);
    for (const std::uint32_t width : {36U, 90U, 180U, 360U}) {
        const auto globe = MovingGlobe::create(*elevation, &*classes, width, width / 2);
        CHECK(globe);
        for (int i = 0; i < 24; ++i) {
            const LatLon center{i == 0   ? 90.0
                                : i == 1 ? -90.0
                                         : 180 * unit(random) - 90,
                                360 * unit(random) - 180};
            const auto camera =
                make_camera({center, 360 * unit(random), 30 * std::pow(60.0, unit(random)),
                             i % 3 == 0 ? 211 : 200, i % 3 == 1 ? 151 : 160});
            CHECK(camera);
            const double share = check_against_oracle(
                *globe, *camera, i % 2 ? TerrainStyle::Relief : TerrainStyle::Map, 1 + i % 5);
            CHECK(share > 0.9);
        }
    }
    // A clip is respected: rows outside it keep what they held.
    {
        const auto camera = make_camera({{20, 30}, 0, 90, 200, 200});
        auto whole = Framebuffer::create(200, 200), parts = Framebuffer::create(200, 200);
        CHECK(camera && whole && parts);
        whole->clear(7);
        parts->clear(7);
        fine->draw(*whole, *camera, TerrainStyle::Relief, 3);
        for (int row = 0; row < 200; row += 37) {
            parts->clip_rows(row, std::min(200, row + 37));
            fine->draw(*parts, *camera, TerrainStyle::Relief, 3);
        }
        CHECK(same_pixels(*whole, *parts));
    }
    // Through the runner: off is byte for byte what it was, on changes the moving frame, and the
    // settled frame is the same either way, in both looks, after a drag and after a zoom.
    const auto atlas = Atlas::parse(kEmbeddedAtlasData, kEmbeddedAtlasSize);
    CHECK(atlas);
    const auto scene = Scene::create(*atlas);
    auto terrain = TerrainScene::create(*elevation, &*classes);
    CHECK(scene && terrain);
    const auto coarse = MovingGlobe::create(*elevation, &*classes, 180, 90);
    CHECK(coarse);
    for (int i = 0; i < 12; ++i) {
        auto model = initial_model(320, 240);
        (void)update(model, RegisterElevation{0, 360, 180});
        model.terrain_style = i % 2 ? TerrainStyle::Relief : TerrainStyle::Map;
        const auto camera = make_camera({{120 * unit(random) - 60, 360 * unit(random) - 180},
                                         20.0 * i,
                                         70 + 300 * unit(random),
                                         320,
                                         240});
        CHECK(camera);
        model.camera = *camera;
        auto plain = Framebuffer::create(320, 240), colored = Framebuffer::create(320, 240),
             direct = Framebuffer::create(320, 240);
        CHECK(plain && colored && direct);
        RefineRunner off(*scene), on(*scene);
        on.set_moving_globe(&*coarse, 2);
        plain->clear(0x5555); // whatever the buffer held before must not show
        colored->clear(0x5555);
        off.render_moving(*plain, model, &*terrain);
        on.render_moving(*colored, model, &*terrain);
        render_globe(*direct, model.camera, *scene, kDefaultPalette, effective_layers(model), true,
                     quality_for(model), &*terrain);
        CHECK(same_pixels(*plain, *direct));
        CHECK(!same_pixels(*colored, *plain));
        CHECK(colored->pixel(0, 0) != 0x5555);
        // The refinement starts over the colored globe: its first steps do not clear it.
        {
            auto settling = model;
            (void)start_refinement(settling);
            auto fb = Framebuffer::create(320, 240);
            CHECK(fb);
            on.render_moving(*fb, model, &*terrain);
            CHECK(on.start(settling, &*fb, &*terrain));
            for (int k = 0; k < 8; ++k)
                on.step(*fb, settling);
            CHECK(on.active());
            CHECK(same_pixels(*fb, *colored));
            on.cancel(nullptr, model.camera);
            on.render_moving(*colored, model, &*terrain);
        }
        const auto settle = [&](RefineRunner& runner, Framebuffer& fb) {
            auto settling = model;
            CHECK(start_refinement(settling).refine);
            CHECK(runner.start(settling, &fb, &*terrain));
            while (runner.active())
                runner.step(fb, settling);
            CHECK(runner.take_outcome()->finished());
        };
        settle(off, *plain);
        settle(on, *colored);
        CHECK(same_pixels(*plain, *colored));
        // A zoom about the center scales the finished frame, colored globe or not.
        model.camera.radius_px *= 1.1;
        CHECK(off.render_moving(*plain, model, &*terrain));
        CHECK(on.render_moving(*colored, model, &*terrain));
        // Not at the rim itself: a settle over a cleared frame leaves stray line pixels there in
        // the frame it keeps for zooming, which a settle over a picture removes.
        long differ = 0;
        for (int y = 0; y < 240; ++y)
            for (int x = 0; x < 320; ++x)
                differ += plain->pixel(x, y) != colored->pixel(x, y) &&
                          std::hypot(x + 0.5 - 160, y + 0.5 - 120) < model.camera.radius_px - 2;
        CHECK(differ == 0L);
    }
    return TEST_MAIN_RESULT();
}
