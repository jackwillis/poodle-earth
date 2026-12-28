// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// Steady-state frame paths must not allocate (docs/architecture.md). This binary replaces the
// global operator new so the allocations inside a measured region can be counted. Each scenario
// runs once to warm up (first-use growth is allowed and documented), then again under the counter.
#include "check.hpp"
#include "globe/find.hpp"
#include "globe/overlays.hpp"
#include "globe/shown_frame.hpp"
#include "globe/zoom.hpp"
#include <cstdio>
#include <cstdlib>
#include <new>
#include <string>
#include <vector>

namespace {
std::size_t g_allocations = 0;
} // namespace

void* operator new(std::size_t size) {
    ++g_allocations;
    void* p = std::malloc(size != 0 ? size : 1);
    if (p == nullptr)
        std::abort();
    return p;
}
void* operator new[](std::size_t size) {
    return operator new(size);
}
// Framebuffer::create uses the nothrow forms, so they are replaced (and counted) as well.
void* operator new(std::size_t size, const std::nothrow_t&) noexcept {
    ++g_allocations;
    return std::malloc(size != 0 ? size : 1);
}
void* operator new[](std::size_t size, const std::nothrow_t&) noexcept {
    return operator new(size, std::nothrow);
}
void operator delete(void* p, const std::nothrow_t&) noexcept {
    std::free(p);
}
void operator delete[](void* p, const std::nothrow_t&) noexcept {
    std::free(p);
}
void operator delete(void* p) noexcept {
    std::free(p);
}
void operator delete(void* p, std::size_t) noexcept {
    std::free(p);
}
void operator delete[](void* p) noexcept {
    std::free(p);
}
void operator delete[](void* p, std::size_t) noexcept {
    std::free(p);
}

using namespace globe;

static std::vector<std::uint8_t> read(const std::string& path) {
    std::vector<std::uint8_t> b;
    if (auto* f = std::fopen(path.c_str(), "rb")) {
        int c;
        while ((c = std::fgetc(f)) != EOF)
            b.push_back(static_cast<std::uint8_t>(c));
        std::fclose(f);
    }
    return b;
}

int main(int argc, char** argv) {
    const std::string root = argc > 1 ? argv[1] : ".";
    auto bytes = read(root + "/tests/data/countries.gpol");
    auto countries = Countries::parse(bytes.data(), bytes.size());
    CHECK(countries);
    if (!countries)
        return 1;
    auto scene = CountryScene::create(*countries);
    CHECK(scene);
    if (!scene)
        return 1;
    const std::vector<Camera> cameras = {
        *make_camera({{0, 26}, 0, 90, 160, 120}),   // the whole country in view
        *make_camera({{0, 26}, 30, 140, 160, 120}), // zoomed in and rotated
        *make_camera({{0, 100}, 0, 90, 160, 120}),  // behind the globe
        *make_camera({{10, 5}, 0, 60, 160, 120}),   // near the limb
    };
    auto fb = Framebuffer::create(160, 120);
    CHECK(fb);
    if (!fb)
        return 1;
    fb->clear(0x1234);

    // Highlight compose: night side plus the focused country with its dither fill.
    {
        Overlays overlays;
        Selection selection; // the Model's, here a plain value
        overlays.attach(&*countries, &*scene, nullptr, nullptr);
        View night;
        night.night = true;
        const auto& c0 = cameras[0];
        const auto picked = overlays.click(
            c0, to_screen(c0, to_camera_space(c0, to_unit_vector({0, 25}))), selection);
        CHECK(picked.has_value());
        selection = *picked;
        CHECK(focused_country(selection).has_value());
        for (const auto& camera : cameras)
            CHECK(overlays.compose(*fb, camera, 0, false, selection, night) != nullptr);
        const std::size_t before = g_allocations;
        constexpr int kRounds = 5;
        for (int round = 0; round < kRounds; ++round)
            for (const auto& camera : cameras)
                CHECK(overlays.compose(*fb, camera, 0, false, selection, night) != nullptr);
        const std::size_t used = g_allocations - before;
        std::printf("highlight compose: %zu allocations in %d composes\n", used,
                    kRounds * static_cast<int>(cameras.size()));
        CHECK(used == 0);
    }

    // ShownFrame with the scale, compass and progress bar stashed into the frame itself.
    {
        Overlays none;
        ShownFrame shown;
        for (int pass = 0; pass < 2; ++pass) {
            const std::size_t before = g_allocations;
            for (const auto& camera : cameras) {
                shown.begin(none, *fb, camera, 0, true, 0.5, {}, {});
                shown.end();
            }
            if (pass == 1) {
                const std::size_t used = g_allocations - before;
                std::printf("shown frame: %zu allocations\n", used);
                CHECK(used == 0);
            }
        }
    }

    // Zoom preview: the column table is sized by the first preview at a given width.
    {
        ZoomPreview zoom;
        Framebuffer* cache = zoom.begin_job(cameras[0], TerrainStyle::Map, 160, 120);
        CHECK(cache != nullptr);
        if (cache == nullptr)
            return 1;
        cache->clear(0x4321);
        zoom.keep_partial(*cache, true, cameras[0]);
        auto zoomed = cameras[0];
        zoomed.radius_px *= 1.5;
        for (int pass = 0; pass < 2; ++pass) {
            const std::size_t before = g_allocations;
            for (int i = 0; i < 4; ++i)
                CHECK(zoom.preview(*fb, zoomed, TerrainStyle::Map, 0, 0x1111));
            if (pass == 1) {
                const std::size_t used = g_allocations - before;
                std::printf("zoom preview: %zu allocations\n", used);
                CHECK(used == 0);
            }
        }
    }

    // Find and Information (#114): the messages, the search and the card, as a front end uses them.
    {
        const auto place_bytes = read(root + "/data/cities.gplc");
        const auto places = Places::parse(place_bytes.data(), place_bytes.size());
        CHECK(places);
        if (!places)
            return 1;
        std::vector<Selection> storage(find_capacity(&*countries, &*places));
        FindList list(&*countries, &*places, storage);
        Overlays overlays;
        overlays.attach(&*countries, &*scene, &*places, nullptr);
        Model model = initial_model(160, 120);
        const std::size_t before = g_allocations;
        const auto send = [&](const Msg& msg) {
            const auto fx = update(model, msg);
            if (fx.find)
                list.follow(model.find);
            if (fx.information)
                CHECK(overlays.information_card(model, Frontend::ClassicMac).line_count != 0);
        };
        send(SetShown{Shown::Find, true});
        for (const char* text : {"m", "me", "mex", "mexico", ""})
            send(SetFindText{FindText(text)});
        send(SetFindFilter{FindFilter::Cities});
        for (int i = 0; i < 5; ++i)
            if (const auto moved = list.by_rows(2))
                send(*moved);
        if (const auto chosen = list.choose(1000))
            send(*chosen);
        CHECK(model.selection.kind == Selection::Kind::Place);
        send(SetShown{Shown::Information, false});
        send(SetShown{Shown::Controls, true});
        send(SetShown{Shown::Information, true});
        send(PickResolved{});
        const std::size_t used = g_allocations - before;
        std::printf("find and information: %zu allocations\n", used);
        CHECK(used == 0);
    }
    return TEST_MAIN_RESULT();
}
