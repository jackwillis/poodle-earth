// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
#include "check.hpp"
#include "globe/daynight.hpp"
#include "globe/overlays.hpp"
#include "globe/shown_frame.hpp"
#include <cstdio>
#include <string>
#include <vector>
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
// What a front end does with a click: pick, then PickResolved through update() into the Model.
// Returns whether the overlay changed (a change of country focus).
static bool click(Overlays& o, Model& model, const Camera& camera, ScreenPoint point) {
    const auto before = focused_country(model.selection);
    const auto picked = o.click(camera, point, model.selection);
    if (picked)
        update(model, PickResolved{*picked});
    return focused_country(model.selection) != before;
}
// A whole click while measuring, as the front end sends it. update() places the point itself.
static Effects measure_click(Model& model, ScreenPoint point) {
    const std::uint64_t t = model.click_ms + 10000;
    update(model, PointerDown{t, point.x, point.y});
    update(model, PointerUp{t + 50});
    return update(model, Tick{t + 50 + kPickDelayMs});
}
static ScreenPoint at(const Camera& camera, double lat, double lon) {
    return to_screen(camera, to_camera_space(camera, to_unit_vector({lat, lon})));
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
    const auto camera = *make_camera({{0, 26}, 0, 90, 160, 120});
    Model model = initial_model(160, 120);
    auto fb = Framebuffer::create(160, 120);
    CHECK(fb);
    if (!fb)
        return 1;
    fb->clear(0x1234);

    Overlays o;
    o.attach(&*countries, &*scene, nullptr, nullptr);
    CHECK(!o.active(model.selection, model.view) &&
          o.compose(*fb, camera, 0, false, model.selection) == nullptr);
    // Nothing is clickable on the globe without places or measuring; off the globe never.
    CHECK(!o.clickable_at(camera, at(camera, 0, 25)));
    CHECK(o.clickable_at(camera, at(camera, 0, 25), {}, true));
    CHECK(!o.clickable_at(camera, {0, 0}, {}, true));
    CHECK(!o.clickable_at(camera, {NAN, 0}, {}, true));
    // A click inside the country focuses it, offers its card once, and draws the overlay.
    CHECK(click(o, model, camera, at(camera, 0, 25)));
    CHECK(focused_country(model.selection) == 2u && o.active(model.selection, model.view));
    const auto card = o.take_card();
    CHECK(card && card->title == "Hole country");
    CHECK(!o.take_card());
    auto* shown = o.compose(*fb, camera, 0, false, model.selection);
    CHECK(shown && shown != &*fb);
    std::size_t changed = 0;
    for (int i = 0; i < 160 * 120; ++i)
        changed += shown->data()[i] != 0x1234;
    CHECK(changed > 100);
    for (int i = 0; i < 160 * 120; ++i)
        CHECK(fb->data()[i] == 0x1234); // the rendered frame is untouched
    // Quick frames (dragging, refining) outline the country but skip the dither fill.
    {
        auto* quick_frame = o.compose(*fb, camera, 0, true, model.selection);
        CHECK(quick_frame != nullptr);
        std::size_t quick_changed = 0;
        for (int i = 0; i < 160 * 120; ++i)
            quick_changed += quick_frame->data()[i] != 0x1234;
        CHECK(quick_changed > 20 && quick_changed < changed); // the outline only
    }
    // A repeat click on the country already focused: the focus is unchanged, so the focus diff asks
    // for no redraw, but the click still resolves to the same country and offers its card again.
    {
        const auto before = focused_country(model.selection);
        const auto repeat = o.click(camera, at(camera, 0, 25), model.selection);
        CHECK(repeat && repeat->kind == Selection::Kind::Country && repeat->index == 2u);
        const auto repeat_card = o.take_card();
        CHECK(repeat_card && repeat_card->title == "Hole country");
        CHECK(!o.take_card());
        CHECK(!click(o, model, camera, at(camera, 0, 25))); // helper: no focus change, no redraw
        CHECK(focused_country(model.selection) == before && before == 2u);
        const auto again_card = o.take_card();
        CHECK(again_card && again_card->title == "Hole country");
    }
    // Clicking the sea, or off the globe, clears the focus (or does nothing).
    CHECK(!click(o, model, camera, {1, 1})); // off the globe: no change
    CHECK(focused_country(model.selection) == 2u);
    CHECK(click(o, model, camera, at(camera, 0, 60)) && !focused_country(model.selection) &&
          !o.active(model.selection, model.view));
    const auto blank = o.take_card(); // clearing the selection offers the blank card, once
    CHECK(blank && blank->title == "Selection" && blank->line_count == 1 &&
          blank->lines[0] == "Nothing is selected.");
    CHECK(!o.take_card());
    CHECK(!click(o, model, camera, at(camera, 0, 60)) &&
          !o.take_card()); // nothing to clear: no card
    CHECK(o.compose(*fb, camera, 0) == nullptr);
    // The same plumbing with a non-trivial Model selection: a Country draws and returns a copy, a
    // Place (or Nothing) draws nothing while no other overlay is active.
    {
        const Selection country{Selection::Kind::Country, 2};
        const Selection place{Selection::Kind::Place, 0};
        CHECK(o.active(country, {}) && !o.active(place, {}) && !o.active(Selection{}, {}));
        auto* drawn = o.compose(*fb, camera, 0, false, country);
        CHECK(drawn != nullptr && drawn != &*fb);
        std::size_t drawn_changed = 0;
        for (int i = 0; drawn && i < 160 * 120; ++i)
            drawn_changed += drawn->data()[i] != 0x1234;
        CHECK(drawn_changed > 100);
        CHECK(o.compose(*fb, camera, 0, true, country) != nullptr);
        CHECK(o.compose(*fb, camera, 0, false, place) == nullptr);
        CHECK(o.compose(*fb, camera, 0, true, place) == nullptr);
        CHECK(o.compose(*fb, camera, 0, false, Selection{}) == nullptr);
    }
    // A click when the country data are not attached (either half missing) picks nothing, offers
    // no card and leaves the caller's selection alone.
    {
        const Selection held{Selection::Kind::Country, 2};
        Overlays none, no_scene, no_countries;
        none.attach(nullptr, nullptr, nullptr, nullptr);
        no_scene.attach(&*countries, nullptr, nullptr, nullptr);
        no_countries.attach(nullptr, &*scene, nullptr, nullptr);
        for (auto* bare : {&none, &no_scene, &no_countries}) {
            const auto result = bare->click(camera, at(camera, 0, 25), held);
            CHECK(!result);
            CHECK(!bare->take_card());
            CHECK(!bare->active(Selection{}, View{}) && bare->active(held, View{}));
        }
        Model other = initial_model(160, 120);
        update(other, PickResolved{held});
        CHECK(!click(none, other, camera, at(camera, 0, 25)));
        CHECK(other.selection == held); // nothing picked, so nothing was sent
    }

    // Measure mode: the first click marks a point, the second yields the distance card.
    model.camera = camera;
    CHECK(update(model, SetShown{Shown::Measure, true}).recompose && model.view.measuring);
    CHECK(!update(model, SetShown{Shown::Measure, true}).recompose); // already on
    CHECK(!o.active(model.selection, model.view));                   // no point yet
    {
        const auto first = measure_click(model, at(camera, 0, 10));
        CHECK(first.recompose && !first.measured && !first.pick && !first.redraw);
        CHECK(o.active(model.selection, model.view));
        CHECK(model.view.measure_a && std::abs(model.view.measure_a->lon_deg - 10) < 1e-6);
        const auto off = measure_click(model, {0, 0}); // off the globe: nothing
        CHECK(!off.recompose && !off.measured && !off.pick && !model.view.measure_b);
        const auto second = measure_click(model, at(camera, 0, 40));
        CHECK(second.recompose && second.measured && !second.pick);
    }
    const auto card_has = [&](const char* text) {
        const auto card = o.measure_card(model.view, model.prefs.units);
        CHECK(card.title == "Distance" && card.line_count == 4);
        return card.lines[2].find(text) != std::string_view::npos;
    };
    CHECK(card_has("3336 km")); // 30 deg of arc
    CHECK(!o.take_card());      // a measurement is not a pick
    CHECK(o.compose(*fb, camera, 0, false, {}, model.view) != nullptr);
    // Preferences remake the card on screen in the new units, once; the same units change nothing.
    CHECK(update(model, SetPreferences{Preferences{Units::Imperial}}).measured);
    CHECK(card_has("2073 mi") && !card_has("km"));
    CHECK(!update(model, SetPreferences{Preferences{Units::Imperial}}).measured);
    // A third click starts over, in the units now in force. An unfinished one has no card to
    // remake.
    CHECK(!measure_click(model, at(camera, 0, 10)).measured && !model.view.measure_b);
    CHECK(!update(model, SetPreferences{Preferences{}}).measured);
    CHECK(!update(model, SetPreferences{Preferences{Units::Imperial}}).measured);
    CHECK(measure_click(model, at(camera, 0, 40)).measured && card_has("2073 mi"));
    CHECK(update(model, SetPreferences{Preferences{}}).measured && card_has("3336 km"));
    CHECK(update(model, SetShown{Shown::Measure, false}).recompose); // leaving clears the points
    CHECK(!o.active(model.selection, model.view) && !model.view.measure_a && !model.view.measure_b);

    // Night: composes without any click, and the time is the caller's.
    {
        const auto before = model.generation;
        const auto fx = update(model, SetShown{Shown::Night, true});
        CHECK(fx.recompose && !fx.redraw && !fx.relabel && model.generation == before);
    }
    const View night = model.view;
    CHECK(night.night && o.active(model.selection, night));
    fb->clear(0xFFFF);
    // 1793793600 is 4 Nov 2026 12:00 UTC: the sun is near Greenwich, so the east limb is night.
    auto* day = o.compose(*fb, camera, 1793793600, false, {}, night);
    CHECK(day != nullptr);
    const auto noon = day->pixel(80, 60);
    CHECK(noon == 0xFFFF); // the middle of this view is in daylight
    // Quick frames (moving, refining) draw only the terminator line, not the shading.
    fb->clear(0xFFFF);
    auto* quick = o.compose(*fb, camera, 1793793600, true, {}, night);
    CHECK(quick != nullptr);
    std::size_t line = 0, shaded = 0;
    for (int i = 0; i < 160 * 120; ++i) {
        line += quick->data()[i] == kTerminatorColor;
        shaded += quick->data()[i] != 0xFFFF && quick->data()[i] != kTerminatorColor;
    }
    CHECK(line > 40 && shaded == 0);
    // Night with a selection: a Country adds its highlight to the shading, a Place changes nothing.
    {
        fb->clear(0xFFFF);
        auto* night_only = o.compose(*fb, camera, 1793793600, false, Selection{}, night);
        CHECK(night_only != nullptr);
        std::size_t night_changed = 0;
        for (int i = 0; night_only && i < 160 * 120; ++i)
            night_changed += night_only->data()[i] != 0xFFFF;
        auto* with_place =
            o.compose(*fb, camera, 1793793600, false, Selection{Selection::Kind::Place, 0}, night);
        CHECK(with_place != nullptr);
        std::size_t place_changed = 0;
        for (int i = 0; with_place && i < 160 * 120; ++i)
            place_changed += with_place->data()[i] != 0xFFFF;
        CHECK(place_changed == night_changed);
        auto* with_country = o.compose(*fb, camera, 1793793600, false,
                                       Selection{Selection::Kind::Country, 2}, night);
        CHECK(with_country != nullptr);
        std::size_t country_changed = 0;
        for (int i = 0; with_country && i < 160 * 120; ++i)
            country_changed += with_country->data()[i] != 0xFFFF;
        CHECK(country_changed > night_changed);
    }
    update(model, SetShown{Shown::Night, false});
    CHECK(o.compose(*fb, camera, 1793793600) == nullptr);
    const Selection place_sel{Selection::Kind::Place, 0};
    const Selection country_sel{Selection::Kind::Country, 2};
    CHECK(o.compose(*fb, camera, 1793793600, false, place_sel) == nullptr);
    CHECK(o.compose(*fb, camera, 1793793600, false, country_sel) != nullptr);
    // The progress bar is opaque and minimal: only the filled part of the bottom ten rows changes,
    // a black edge on top and white below; nothing above it, nothing right of it.
    {
        for (const double fraction : {0.0, 0.5, 1.0}) {
            fb->clear(0x1234);
            draw_progress_bar(*fb, fraction);
            const int filled = static_cast<int>(fraction * 160);
            std::size_t changed = 0;
            for (int y = 0; y < 120; ++y)
                for (int x = 0; x < 160; ++x) {
                    const auto v = fb->pixel(x, y);
                    changed += v != 0x1234;
                    if (y < 110 || x >= filled)
                        CHECK(v == 0x1234);
                    else
                        CHECK(v == (y == 110 ? kProgressEdge : kProgressFill));
                }
            CHECK(changed == static_cast<std::size_t>(filled) * 10);
        }
        Overlays bar;
        bar.attach(&*countries, &*scene, nullptr, nullptr);
        CHECK(bar.compose(*fb, camera, 0, true) == nullptr); // the bar alone never copies the frame
    }
    // ShownFrame: the shared builder. A bar alone goes into the frame itself for one conversion and
    // is taken out again by end(); with an overlay active it goes on the copy and the frame is
    // never touched.
    {
        Overlays plain;
        plain.attach(&*countries, &*scene, nullptr, nullptr);
        fb->clear(0x2222);
        ShownFrame shown;
        const auto& with_bar = shown.begin(plain, *fb, camera, 0, false, 0.5, {}, {});
        CHECK(&with_bar == &*fb && shown.bar() && !shown.quick());
        CHECK(fb->pixel(10, 115) == kProgressFill && fb->pixel(100, 115) == 0x2222);
        shown.end();
        for (int i = 0; i < 160 * 120; ++i)
            CHECK(fb->data()[i] == 0x2222);
        const auto& none = shown.begin(plain, *fb, camera, 0, true, -1.0, {}, {});
        CHECK(&none == &*fb && !shown.bar());
        shown.end();
        Overlays focused;
        focused.attach(&*countries, &*scene, nullptr, nullptr);
        CHECK(click(focused, model, camera, at(camera, 0, 25)));
        const auto& copy = shown.begin(focused, *fb, camera, 0, false, 0.5, model.selection, {});
        CHECK(&copy != &*fb && shown.bar() && shown.quick());
        CHECK(copy.pixel(10, 115) == kProgressFill);
        for (int i = 0; i < 160 * 120; ++i)
            CHECK(fb->data()[i] == 0x2222); // the frame was never drawn on
        shown.end();
        const auto& settled_copy =
            shown.begin(focused, *fb, camera, 0, true, -1.0, model.selection, {});
        CHECK(&settled_copy != &*fb && !shown.quick() && !shown.bar());
        shown.end();
    }
    // The settled rule and the bar fraction come from the model.
    {
        Model m = initial_model(160, 120);
        CHECK(!frame_settled(m, false)); // still moving
        m.stage = QualityStage::Refine;
        CHECK(frame_settled(m, false) && !frame_settled(m, true));
        CHECK(bar_progress(m, nullptr) < 0.0); // nothing refining: no bar
        m.refine_active = true;
        m.elevations[0] = {360, 180};
        const double none_yet = bar_progress(m, nullptr);
        CHECK(none_yet >= 0.0 && none_yet < 0.01);
    }
    Overlays clock_overlay;
    fb->clear(0xFFFF);
    // A clock correction backwards must refresh the shade immediately.
    const auto* midnight =
        clock_overlay.compose(*fb, camera, 1793793600 + 12 * 60 * 60, false, {}, night);
    CHECK(midnight && midnight->pixel(80, 60) != 0xFFFF);
    const auto* rewound = clock_overlay.compose(*fb, camera, 1793793600, false, {}, night);
    CHECK(rewound && rewound->pixel(80, 60) == 0xFFFF);

    // Resizing either axis replaces a retained overlay copy. Composing must leave the base intact.
    for (const auto& dims : {std::pair{180, 120}, std::pair{180, 140}}) {
        auto resized = Framebuffer::create(dims.first, dims.second);
        const auto resized_camera = make_camera({{0, 26}, 0, 90, dims.first, dims.second});
        CHECK(resized && resized_camera);
        if (!resized || !resized_camera)
            return 1;
        resized->clear(0x4321);
        const auto* result =
            clock_overlay.compose(*resized, *resized_camera, 1793793600, false, {}, night);
        CHECK(result && result != &*resized && result->width() == dims.first &&
              result->height() == dims.second);
        CHECK(result && result->pixel(0, 0) == 0x4321);
        CHECK(resized->pixel(dims.first / 2, dims.second / 2) == 0x4321);
    }
    return TEST_MAIN_RESULT();
}
