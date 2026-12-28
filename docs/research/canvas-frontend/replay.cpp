// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// Research experiment (#178), not a product. See README.md.
#include "canvas_frontend.hpp"
#include "globe/crc32.hpp"
#include "globe/embedded_atlas.hpp"
#include "globe/embedded_countries.hpp"
#include "globe/embedded_elevation.hpp"
#include "trace_script.hpp"
#include <chrono>
#include <cstdio>
#include <string>
using namespace globe;
// main TRACE: replays it on a virtual 60 Hz frame clock, prints model state and the picture's CRC.
int main(int argc, char** argv) {
    std::string text;
    std::FILE* f = std::fopen(argc > 1 ? argv[1] : "trace.txt", "rb");
    if (!f)
        return 2;
    for (int c; (c = std::fgetc(f)) != EOF;)
        text += static_cast<char>(c);
    std::fclose(f);
    std::vector<Msg> script;
    const auto got = load_trace(text, script, true);
    if (!got.ok) {
        std::printf("bad line %zu\n", got.bad_line);
        return 2;
    }
    const auto atlas = Atlas::parse(kEmbeddedAtlasData, kEmbeddedAtlasSize);
    const auto scene = Scene::create(*atlas);
    ElevationPacks packs;
    if (!packs.initialize(kEmbeddedElevationData, kEmbeddedElevationSize))
        return 2;
    const auto countries = Countries::parse(kEmbeddedCountriesData, kEmbeddedCountriesSize);
    const auto country_scene = CountryScene::create(*countries);
    Overlays overlays;
    overlays.attach(&*countries, &*country_scene, nullptr, nullptr);
    CanvasFrontend app(*scene, packs, overlays, 400, 300);
    std::uint64_t now = 0;
    unsigned turns = 0;
    double worst = 0, total = 0;
    const auto turn = [&] {
        now += 16;
        const auto a = std::chrono::steady_clock::now();
        const auto r = app.turn(now, 8);
        const double ms =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count();
        worst = std::max(worst, ms);
        total += ms;
        ++turns;
        return r;
    };
    const auto line = [&](const char* what) {
        const auto& m = app.model();
        std::printf("%s turn %u gen %llu stage %d level %u fx %.17g fy %.17g r %.17g sel %d/%u "
                    "shows %u crc %08x\n",
                    what, turns, (unsigned long long)m.generation, (int)m.stage, m.refine_level,
                    m.camera.forward.x, m.camera.forward.y, m.camera.radius_px,
                    (int)m.selection.kind, m.selection.index, app.shows,
                    crc32(app.pixels().data(), app.pixels().size()));
    };
    const auto settle = [&] {
        for (int i = 0; i < 5000; ++i)
            if (turn() == CanvasFrontend::kIdle)
                return true;
        return false;
    };
    app.message(Tick{now}, now);
    if (!settle())
        return 1;
    line("start");
    for (const auto& msg : script) {
        if (const auto* r = std::get_if<Resize>(&msg))
            app.resize(r->width, r->height, now);
        else
            app.message(msg, now);
        turn();
        line("msg");
    }
    const bool ok = settle();
    line(ok ? "settled" : "NOT SETTLED");
    std::fprintf(stderr, "%u turns, mean %.3f ms, worst %.3f ms\n", turns, total / turns, worst);
    return ok ? 0 : 1;
}
