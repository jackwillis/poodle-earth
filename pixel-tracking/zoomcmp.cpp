// Prints a hash of the working frame after every render and refinement step of wheel-zoom
// sequences, some cut short by more input, so builds can be compared frame by frame.
#include "globe/atlas.hpp"
#include "globe/embedded_atlas.hpp"
#include "globe/embedded_elevation.hpp"
#include "globe/embedded_places.hpp"
#include "globe/refine_runner.hpp"
#include "elevation_packs.hpp"
#include <cstdio>
using namespace globe;
int main() {
    auto atlas = Atlas::parse(kEmbeddedAtlasData, kEmbeddedAtlasSize);
    auto scene = Scene::create(*atlas);
    auto places = PlaceScene::create(*Places::parse(kEmbeddedPlacesData, kEmbeddedPlacesSize));
    unsigned previews = 0, over = 0, finished = 0, cut = 0; unsigned long frames = 0;
    for (auto [w, h] : {std::pair{640, 480}, std::pair{333, 251}, std::pair{420, 440}})
        for (int style = 0; style < 2; ++style)
            for (unsigned seed = 1; seed <= 4; ++seed) {
                ElevationPacks packs;
                if (!packs.initialize(kEmbeddedElevationData, kEmbeddedElevationSize)) return 2;
                auto fb = Framebuffer::create(w, h);
                Model m = initial_model(w, h);
                packs.register_levels(m);
                if (style) update(m, CommandIssued{1, Command::CycleStyle});
                RefineRunner r(*scene); r.set_places(&*places);
                std::uint64_t t = 1000; unsigned rng = seed * 7919;
                auto next = [&](unsigned n) { rng = rng * 1664525U + 1013904223U; return (rng >> 8) % n; };
                auto log = [&](const char* k) {
                    std::uint64_t x = 1469598103934665603ULL;
                    for (int y = 0; y < h; ++y) for (int i = 0; i < w; ++i) x = (x ^ fb->pixel(i, y)) * 1099511628211ULL;
                    ++frames; std::printf("%s %d %016llx\n", k, m.refine_level, (unsigned long long)x); };
                bool preview = false;
                for (int n = 0; n < 14; ++n) {
                    if (n) { r.cancel(&*fb, m.camera);
                        if (next(5) == 0) update(m, CommandIssued{t += 40, Command::Left});
                        else update(m, Wheel{t += 40, next(3) == 0 ? -1 : 1}); }
                    preview = r.render_moving(*fb, m, packs.for_model(m)); previews += preview; log(preview ? "preview" : "moving");
                    if (next(4) == 0) continue;
                    Effects fx{}; for (int i = 0; i < 4 && !fx.refine; ++i) fx = update(m, Tick{t += 300});
                    int stop = next(3) == 0 ? 3 + (int)next(20) : 1 << 30;
                    while (fx.refine && stop > 0) {
                        over += quality_for(m).preserve_bitmap || preview; preview = false;
                        if (!r.start(m, &*fb, packs.for_model(m))) { std::puts("refused"); break; }
                        while (r.active() && stop-- > 0) { r.step(*fb, m, 64 * 40); log("step"); }
                        if (r.active()) { ++cut; break; }
                        fx = update(m, RefinementFinished{m.generation, m.refine_level}); ++finished;
                    }
                }
            }
    std::fprintf(stderr, "frames %lu, zoom previews %u, jobs over a picture %u, jobs finished %u, cut short %u\n", frames, previews, over, finished, cut);
}
