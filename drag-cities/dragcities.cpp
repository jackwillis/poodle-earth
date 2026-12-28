// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// Held drags at a whole globe and at regional zooms: names and dots as the front ends place them,
// with and without --drag-cities (#346 experiment). Scratch measurement, approximate letter widths.
#include "globe/atlas.hpp"
#include "globe/countries.hpp"
#include "globe/embedded_atlas.hpp"
#include "globe/embedded_countries.hpp"
#include "globe/embedded_places.hpp"
#include "globe/map_names.hpp"
#include "globe/refine_runner.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <map>
#include <vector>
using namespace globe;
struct Faces { int width[3] = {6, 6, 5}; int current = 0; };
void* use(void* f, NameFace x) { static_cast<Faces*>(f)->current = (int)x; return f; }
std::optional<LabelMetrics> measure(void* p, std::string_view t, LabelRole) {
    auto& f = *static_cast<const Faces*>(p);
    return LabelMetrics{0, (int)t.size() * f.width[f.current], 9, 3};
}
double now() { return std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
bool hit(const LabelBox& x, const LabelBox& y) { return x.left < y.right && y.left < x.right && x.top < y.bottom && y.top < x.bottom; }
struct Stat { std::vector<double> v; void add(double x) { v.push_back(x); }
    double at(double q) { std::sort(v.begin(), v.end()); return v.empty() ? 0 : v[(size_t)(q * (v.size() - 1))]; } };
int main() {
    auto c = Countries::parse(kEmbeddedCountriesData, kEmbeddedCountriesSize);
    auto p = Places::parse(kEmbeddedPlacesData, kEmbeddedPlacesSize);
    auto s = PlaceScene::create(*p);
    auto atlas = Atlas::parse(kEmbeddedAtlasData, kEmbeddedAtlasSize);
    auto world = Scene::create(*atlas);
    auto cn = c->label_candidates(), pn = p->label_candidates();
    NameSources src{cn, &*p, pn, &*s};
    Faces fc; NameMeasure m{use, &fc, measure}; NameBuffers b(p->count());
    auto fb = Framebuffer::create(640, 480);
    const double centres[8][2] = {{48, 10}, {22, 78}, {32, 115}, {40, -80}, {8, 2}, {-15, -50}, {32, 45}, {37, 138}};
    std::printf("640x480; per frame unless noted. blink = a name well inside the view that left and came back within 15 frames, per 100 frames\n");
    std::printf("radius px/fr cities? | dots  countries cities(max) letters | cblink tblink | dots under a country name | at release: -names +names | choose us p50/p99  move us p50/p99  dots us  render us\n");
    for (double radius : {202., 408., 900., 2000.})
        for (double px : {4., 12.})
            for (bool cities : {false, true}) {
                long frames = 0, nd = 0, nc = 0, nt = 0, mt = 0, let = 0, bc = 0, bt = 0, cov = 0, rm = 0, rp = 0, turns = 0;
                Stat choose, move, dots, render;
                for (int path = 0; path < 32; ++path) {
                    const double deg = px * 57.2958 / radius;
                    const double head = (path / 8) * 1.5708 + .4;
                    std::vector<PlacedLabel> held(kMaxMapNames), fresh(kMaxMapNames);
                    std::vector<std::uint8_t> forms(cn.size());
                    std::vector<std::size_t> kept(kMaxPlacedLabels);
                    LabelPlacement up; LabelPlacementKey key; Camera last{};
                    bool in_drag = false; unsigned since = 0;
                    using Shown = std::map<long, LabelBox>;
                    Shown prev; std::map<long, int> gone;
                    auto names = [&](const LabelPlacement& k, const std::vector<PlacedLabel>& o) {
                        Shown r; size_t n = k.countries + k.large_cities + k.small_cities;
                        for (size_t i = 0; i < n; ++i) r[(long)o[i].candidate + (i < k.countries ? 0 : 1000)] = o[i].box;
                        return r; };
                    for (int f = 0; f <= 60; ++f) {
                        double back = f <= 30 ? f : 60 - f; // out and back
                        double la = std::clamp(centres[path % 8][0] + std::sin(head) * back * deg, -80., 80.);
                        double lo = std::fmod(centres[path % 8][1] + std::cos(head) * back * deg + 540, 360) - 180;
                        auto cam = *make_camera({{la, lo}, 0, radius, 640, 480});
                        if (f == 0) { up = place_map_names(cam, src, {}, {.countries = true, .cities = true}, m, {}, b, held); up.key = key; last = cam; prev = names(up, held); continue; }
                        double t = now();
                        if (in_drag && !drag_selection_due(since, 4)) {
                            up = reattach_map_names(last, cam, src, up, held); up.key = key; ++since; move.add(now() - t);
                        } else {
                            auto k = previous_country_candidates(up, held, kept);
                            hold_name_forms(true, in_drag, up, held, forms);
                            up = place_map_names(cam, src, {}, {.countries = true, .cities = cities, .reserve_cities = true, .longest_forms = forms}, m, std::span<const size_t>(kept).first(k), b, held);
                            up.key = key; in_drag = true; since = 0; choose.add(now() - t);
                        }
                        last = cam;
                        if (path < 8 && f % 6 == 0) {
                            t = now(); render_globe(*fb, cam, *world, kDefaultPalette, Layers{}, true, RenderQuality{}); render.add(now() - t);
                            t = now(); s->draw(*fb, cam); dots.add(now() - t);
                        }
                        auto cur = names(up, held);
                        std::vector<PlacedLabel> boxes; s->dot_boxes(cam, boxes);
                        ++frames; nd += boxes.size(); nc += up.countries; long nowt = up.large_cities + up.small_cities; nt += nowt; mt = std::max(mt, nowt);
                        for (size_t i = 0; i < up.countries; ++i) { let += label_form(cn[held[i].candidate], held[i].form).size(); for (auto& d : boxes) cov += hit(held[i].box, d.box); }
                        for (size_t i = up.countries; i < up.countries + nowt; ++i) let += pn[held[i].candidate].text.size();
                        for (auto& [id, x] : prev) if (!cur.count(id)) {
                            auto a = id < 1000 ? cn[id].anchor : pn[id - 1000].anchor; auto at = label_point(cam, a);
                            if (!at || to_camera_space(cam, a).z < .35 || at->x < 45 || at->x > 595 || at->y < 12 || at->y > 468) continue;
                            if (f > 1) gone[id] = f; }
                        for (auto& [id, x] : cur) if (!prev.count(id) && gone.count(id)) { if (f - gone[id] <= 15) (id < 1000 ? bc : bt)++; gone.erase(id); }
                        prev = cur;
                    }
                    auto k = place_map_names(last, src, {}, {.countries = true, .cities = true}, m, {}, b, fresh);
                    auto fin = names(k, fresh); ++turns;
                    for (auto& [id, x] : prev) rm += !fin.count(id);
                    for (auto& [id, x] : fin) rp += !prev.count(id);
                }
                double F = frames;
                std::printf("%5.0f %4.0f %5s | %5.1f %6.1f %6.1f (%ld) %6.0f | %5.1f %5.1f | %5.2f | %5.1f %5.1f | %6.1f %6.1f  %5.2f %5.2f  %5.2f %7.0f\n", radius, px, cities ? "on" : "off", nd / F, nc / F, nt / F, mt, let / F, 100 * bc / F, 100 * bt / F, cov / F, (double)rm / turns, (double)rp / turns, choose.at(.5), choose.at(.99), move.at(.5), move.at(.99), dots.at(.5), render.at(.5));
            }
}
