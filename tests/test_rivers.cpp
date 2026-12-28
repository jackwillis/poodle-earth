// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// The experimental river file (#31, #53): what is refused, what a failed allocation leaves behind,
// and that a view without rivers keeps every pixel and every step of the work.
#include "atlas_util.hpp"
#include "check.hpp"
#include "globe/render.hpp"
#include "globe/terrain.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <string>
#include <utility>

namespace {
unsigned fail_in = 0; // the n-th nothrow allocation from now fails; 0: none
}
void* operator new[](std::size_t n, const std::nothrow_t&) noexcept {
    if (fail_in != 0 && --fail_in == 0)
        return nullptr;
    return std::malloc(n == 0 ? 1 : n);
}
void operator delete[](void* p) noexcept {
    std::free(p);
}
void operator delete[](void* p, std::size_t) noexcept {
    std::free(p);
}
void* operator new[](std::size_t n) {
    void* p = std::malloc(n == 0 ? 1 : n);
    if (p == nullptr)
        std::abort();
    return p;
}

using namespace globe;
using atlas_util::Bytes;

namespace {
constexpr std::uint16_t kVersion = 0x8001;

Bytes river_bytes() {
    return atlas_util::make_atlas(
        {{3, {{32768, 16384}, {36408, 16384}}}, {4, {{36408, 16384}, {36408, 20024}}}}, "rivers",
        kVersion);
}

AtlasError river_error(const Bytes& b) {
    AtlasError e = AtlasError::Ok;
    const auto parsed = Atlas::parse_rivers(b.data(), b.size(), &e);
    CHECK(parsed.has_value() == (e == AtlasError::Ok));
    return e;
}

bool same(const Framebuffer& a, const Framebuffer& b) {
    return std::memcmp(a.data(), b.data(), a.byte_size()) == 0;
}

void test_file() {
    const auto good = river_bytes();
    CHECK(river_error(good) == AtlasError::Ok);
    // Each reader refuses the other's file.
    AtlasError e = AtlasError::Ok;
    CHECK(!Atlas::parse(good.data(), good.size(), &e) && e == AtlasError::UnsupportedVersion);
    const std::vector<atlas_util::Point> two = {{0, 0}, {1, 1}};
    CHECK(river_error(atlas_util::make_atlas({{1, two}}, "")) == AtlasError::UnsupportedVersion);
    CHECK(river_error(atlas_util::make_atlas({{3, two}}, "", 2)) == AtlasError::UnsupportedVersion);
    for (const std::uint8_t layer : {0, 1, 2, 5, 255})
        CHECK(river_error(atlas_util::make_atlas({{layer, two}}, "", kVersion)) ==
              AtlasError::BadLayer);
    for (const std::uint8_t layer : {3, 4}) { // the shipped format did not gain layers
        const auto b = atlas_util::make_atlas({{layer, two}}, "");
        CHECK(!Atlas::parse(b.data(), b.size(), &e) && e == AtlasError::BadLayer);
    }
    CHECK(river_error(atlas_util::make_atlas({{3, {{0, 0}}}}, "", kVersion)) ==
          AtlasError::BadPointCount);
    CHECK(river_error(atlas_util::make_atlas({{3, {{0, 0}, {0, 32769}}}}, "", kVersion)) ==
          AtlasError::BadLatitude);
    // Cut anywhere, one byte too long, or any single byte changed: refused. The checksum does not
    // cover itself or the first 20 bytes, so changes there meet the other checks.
    for (std::size_t n = 0; n < good.size(); ++n)
        CHECK(river_error(Bytes(good.begin(), good.begin() + static_cast<std::ptrdiff_t>(n))) !=
              AtlasError::Ok);
    auto longer = good;
    longer.push_back(0);
    CHECK(river_error(longer) == AtlasError::SizeMismatch);
    for (std::size_t i = 0; i < good.size(); ++i) {
        auto bad = good;
        bad[i] ^= 0x41;
        CHECK(river_error(bad) != AtlasError::Ok);
    }
    CHECK(!Atlas::parse_rivers(nullptr, 0, &e) && e == AtlasError::TooShort);
}

// Steps two jobs together and compares the frame after every step, not only at the end.
bool same_steps(const Camera& camera, const Scene& a, const Scene& b, RenderQuality quality,
                TerrainScene* terrain_a, TerrainScene* terrain_b) {
    auto fa = Framebuffer::create(camera.width, camera.height);
    auto fb = Framebuffer::create(camera.width, camera.height);
    CHECK(fa && fb);
    fa->clear(0);
    fb->clear(0);
    RefinementJob ja(camera, a, kDefaultPalette, {}, quality, 1, terrain_a);
    RefinementJob jb(camera, b, kDefaultPalette, {}, quality, 1, terrain_b);
    while (ja.active() || jb.active()) {
        const auto ra = ja.step(*fa, 1, 13);
        const auto rb = jb.step(*fb, 1, 13);
        if (ra.work_units != rb.work_units || ra.band_ready != rb.band_ready || !same(*fa, *fb))
            return false;
    }
    return ja.end() == JobEnd::Finished && jb.end() == JobEnd::Finished;
}

Bytes read(const std::string& path) {
    Bytes b;
    if (auto* f = std::fopen(path.c_str(), "rb")) {
        for (int c = std::fgetc(f); c != EOF; c = std::fgetc(f))
            b.push_back(static_cast<std::uint8_t>(c));
        std::fclose(f);
    }
    return b;
}

void test_drawing(const std::string& root) {
    const auto atlas_data = read(root + "/data/atlas.gatl");
    const auto atlas = Atlas::parse(atlas_data.data(), atlas_data.size());
    CHECK(atlas);
    if (!atlas)
        return;
    const auto data = river_bytes();
    const auto rivers = Atlas::parse_rivers(data.data(), data.size());
    const auto plain = Scene::create(*atlas);
    MemoryLedger ledger;
    auto scene = Scene::create(*atlas, &ledger);
    CHECK(rivers && plain && scene);
    const auto before = scene->bytes();
    const auto near = make_camera({{10, 10}, 0, kRiverMinRadiusPx, 240, 180});
    const auto far = make_camera({{10, 10}, 0, kRiverMinRadiusPx - 1, 240, 180});
    auto want = Framebuffer::create(240, 180), got = Framebuffer::create(240, 180);
    CHECK(near && far && want && got);

    // Either allocation refused: no rivers, nothing charged, same pictures and same steps.
    for (unsigned n : {1U, 2U}) {
        fail_in = n;
        CHECK(!scene->add_rivers(*rivers, &ledger));
        CHECK(fail_in == 0);
        const auto s = ledger.snapshot();
        CHECK(scene->rivers() == nullptr && scene->bytes() == before);
        CHECK(s.total_current == before && !s.accounting_error);
        CHECK(s.categories[static_cast<std::size_t>(MemoryCategory::Scene)].failed_allocations ==
              n);
        render_globe(*want, *near, *plain, kDefaultPalette, {});
        render_globe(*got, *near, *scene, kDefaultPalette, {});
        CHECK(same(*want, *got));
        CHECK(same_steps(*near, *plain, *scene, {}, nullptr, nullptr));
    }

    CHECK(scene->add_rivers(*rivers, &ledger));
    const auto cost = 4 * sizeof(Vec3) + 2 * sizeof(PolylineCap);
    CHECK(scene->bytes() == before + cost && ledger.snapshot().total_current == before + cost);
    CHECK(!scene->add_rivers(*rivers, &ledger)); // once only
    CHECK(ledger.snapshot().total_current == before + cost);

    // Below the radius, or switched off: the plain picture and the plain steps.
    CHECK(same_steps(*far, *plain, *scene, {}, nullptr, nullptr));
    Layers off;
    off.rivers = false;
    render_globe(*want, *near, *plain, kDefaultPalette, {});
    render_globe(*got, *near, *scene, kDefaultPalette, off);
    CHECK(same(*want, *got));

    // From the radius on, both kinds of line are drawn, and refinement ends with the same picture
    // as one pass.
    render_globe(*got, *near, *scene, kDefaultPalette, {});
    CHECK(!same(*want, *got));
    const auto shows = [&](LatLon at, Rgb565 color) {
        const auto p = to_screen(*near, to_camera_space(*near, to_unit_vector(at)));
        for (int y = -1; y <= 1; ++y)
            for (int x = -1; x <= 1; ++x)
                if (got->pixel(static_cast<int>(p.x) + x, static_cast<int>(p.y) + y) == color)
                    return true;
        return false;
    };
    CHECK(shows({0, 10}, kDefaultPalette.river));  // the river, along the equator
    CHECK(shows({10, 20}, kDefaultPalette.river)); // the line through a lake
    auto refined = Framebuffer::create(240, 180);
    CHECK(refined);
    RefinementJob job(*near, *scene, kDefaultPalette, {}, {}, 1);
    while (job.active())
        job.step(*refined, 1, 7);
    CHECK(same(*refined, *got));

    // Over terrain, in both looks: lines first or last, with the pixel list or the scan, the
    // settled picture is the same, has rivers, and differs from the one without them. Without
    // rivers to draw, every step is the plain scene's step.
    const auto grid = read(root + "/data/elevation-1deg.gelv");
    const auto elevation = Elevation::parse(grid.data(), grid.size());
    CHECK(elevation);
    if (!elevation)
        return;
    auto terrain_a = TerrainScene::create(*elevation), terrain_b = TerrainScene::create(*elevation);
    CHECK(terrain_a && terrain_b);
    if (!terrain_a || !terrain_b)
        return;
    for (const auto style : {TerrainStyle::Relief, TerrainStyle::Map}) {
        RenderQuality q{1.5, true, 0, style};
        const auto settle = [&](const Scene& from, Framebuffer& into) {
            RefinementJob work(*near, from, kDefaultPalette, {}, q, 1, &*terrain_a);
            while (work.active())
                work.step(into, 1, 256);
            CHECK(work.end() == JobEnd::Finished);
        };
        settle(*plain, *want);
        settle(*scene, *got);
        CHECK(!same(*want, *got));
        CHECK(shows({0, 10}, palette_for_style(kDefaultPalette, style).river));
        q.lines_first = true;
        for (const std::size_t limit : {std::size_t{1}, std::size_t{100000}}) {
            q.line_list_limit = limit;
            settle(*scene, *refined);
            CHECK(same(*refined, *got));
        }
        q.line_list_limit = 0;
        CHECK(same_steps(*far, *plain, *scene, q, &*terrain_a, &*terrain_b));
    }
    render_globe(*want, *near, *plain, kDefaultPalette, {});
    render_globe(*got, *near, *scene, kDefaultPalette, {});

    // The owner of the rivers moves with the scene.
    Scene moved(std::move(*scene));
    auto other = Scene::create(*atlas);
    CHECK(other);
    *other = std::move(moved);
    refined->clear(0);
    render_globe(*refined, *near, *other, kDefaultPalette, {});
    CHECK(same(*refined, *got) && ledger.snapshot().total_current == before + cost);
    auto replacement = Scene::create(*atlas);
    CHECK(replacement);
    *other = std::move(*replacement); // a scene without rivers replaces one with them
    CHECK(other->rivers() == nullptr && ledger.snapshot().total_current == 0);
    render_globe(*refined, *near, *other, kDefaultPalette, {});
    CHECK(same(*refined, *want) && !ledger.snapshot().accounting_error);
}
} // namespace

int main(int argc, char** argv) {
    test_file();
    test_drawing(argc > 1 ? argv[1] : ".");
    return TEST_MAIN_RESULT();
}
