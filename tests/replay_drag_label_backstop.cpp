// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
//
// This opt-in probe uses the same in-process X11 adapter as test_x11_approved_repaint.
// Only the probe can make elapsed time bring the existing frame-based selection forward.
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/cursorfont.h>
#include <X11/keysym.h>
#include <sys/resource.h>
#include <sys/select.h>

#include <algorithm>
#include <array>
#include <bitset>
#include <cerrno>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#define main x11_program_main
#define private public
// NOLINTNEXTLINE(bugprone-suspicious-include)
#include "../src/platform/x11/main.cpp"
#undef private
#undef main

namespace {

constexpr int kBackstopMs = 150;
using Names = std::bitset<kMaxLabelCandidates>;

std::span<const PlacedLabel> country_placement(const App& app) {
    return std::span(app.placed_labels_).first(app.placement_.countries);
}

Names names_in(std::span<const PlacedLabel> labels) {
    Names names;
    for (const auto& label : labels)
        names.set(label.candidate);
    return names;
}

void print_names(const Names& names) {
    for (std::size_t id = 0; id < names.size(); ++id)
        if (names[id])
            std::printf("%zu;", id);
}

std::optional<LabelMetrics> measure(void* context, std::string_view text, LabelRole) {
    int direction, ascent, descent;
    XCharStruct bounds{};
    XTextExtents(static_cast<XFontStruct*>(context), text.data(), static_cast<int>(text.size()),
                 &direction, &ascent, &descent, &bounds);
    return LabelMetrics{bounds.lbearing, bounds.rbearing + 1, bounds.ascent, bounds.descent + 1};
}

struct Shadow {
    Names selected;
    Names fits_alone;
    Names front;
    Names fits_without_dots;
    Names fits_when_reattached;
};

Shadow full_selection_shadow(const App& app) {
    Shadow shadow;
    const auto candidates = std::span(app.country_labels_);
    const auto& camera = app.model_.camera;
    auto* font = app.label_bold_font_ ? app.label_bold_font_ : app.label_font_;
    std::vector<PlacedLabel> dots;
    app.place_scene_->dot_boxes(camera, dots);
    std::array<PlacedLabel, kMaxPlacedLabels> labels{};
    std::array<std::size_t, kMaxPlacedLabels> prior{};
    const auto kept = previous_country_candidates(app.placement_, country_placement(app), prior);
    const auto count =
        place_labels(camera, candidates, measure, font, labels, dots, std::span(prior).first(kept));
    shadow.selected = names_in(std::span(labels).first(count));
    for (std::size_t id = 0; id < candidates.size(); ++id) {
        shadow.front[id] = is_front(to_camera_space(camera, candidates[id].anchor));
        const auto single = candidates.subspan(id, 1);
        const auto out = std::span(labels).first(1);
        shadow.fits_without_dots[id] = place_labels(camera, single, measure, font, out) == 1;
        shadow.fits_alone[id] = place_labels(camera, single, measure, font, out, dots) == 1;
    }
    // An attached label must keep its old offset. Its painted box can hit the limb even when
    // a fresh placement at the new view would fit. Test each previous box without neighbours.
    for (const auto& previous : country_placement(app)) {
        auto single = previous;
        shadow.fits_when_reattached[previous.candidate] =
            reattach_labels(app.label_camera_, camera, candidates, std::span(&single, 1)) == 1;
    }
    return shadow;
}

struct Sample {
    int ms;
    double x;
    double y;
};

enum class Mode { semantic, frames };

bool replay(App& app, const Camera& start, std::span<const Sample> samples, int release_ms,
            Mode mode, bool backstop) {
    constexpr std::uint64_t base_ms = 10000;
    if (!app.init() || !app.label_font_ || !app.place_scene_ || app.country_labels_.empty() ||
        app.country_labels_.size() > kMaxLabelCandidates)
        return false;
    std::fprintf(stderr, "font=%.*s bold=%d country_candidates=%zu cap=%zu\n",
                 static_cast<int>(app.label_family_.size()), app.label_family_.data(),
                 app.label_bold_font_ != nullptr, app.country_labels_.size(), kMaxPlacedLabels);
    app.model_.camera = start;
    app.city_names_ = false; // Country-only fixture. Country selection still avoids dot boxes.
    app.apply(Tick{base_ms - 1000});
    app.apply(Tick{base_ms - 500});
    app.apply(Tick{base_ms - 499});
    while (app.runner_.active())
        app.refine_step();
    app.present();
    app.need_redraw_ = false;
    if (!labels_ready(app.model_) || country_placement(app).empty())
        return false;
    app.apply(PointerDown{base_ms - 1, start.center_x, start.center_y});

    int last_selection_ms = 0;
    for (const auto& sample : samples) {
        app.apply(PointerMove{base_ms + static_cast<std::uint64_t>(sample.ms), sample.x, sample.y});
        if (!app.need_redraw_ || !presentation_held(app.model_))
            return false;
        const auto old_full = app.drag_label_placements_;
        const auto old_attach = app.drag_label_reattaches_;
        const auto old_placement_ms = app.drag_label_placement_ms_;
        const auto old_reattach_ms = app.drag_label_reattach_ms_;
        Shadow shadow;
        if (mode == Mode::semantic)
            shadow = full_selection_shadow(app);
        // Advance only on a changed presentation. The adapter's full placement resets its frame
        // counter. Reset the timestamp only after that same full placement actually runs.
        const auto cadence = static_cast<unsigned>(app.opt_.drag_label_cadence);
        const bool elapsed_due = backstop && old_full != 0 &&
                                 sample.ms - last_selection_ms >= kBackstopMs &&
                                 !drag_selection_due(app.drag_frames_since_selection_, cadence);
        if (elapsed_due)
            app.drag_frames_since_selection_ = cadence - 1;
        if (mode == Mode::frames)
            app.present();
        else
            app.place_map_labels();
        app.need_redraw_ = false;

        const bool selected = app.drag_label_placements_ == old_full + 1;
        const bool attached = app.drag_label_reattaches_ == old_attach + 1;
        if (selected == attached)
            return false;
        if (selected)
            last_selection_ms = sample.ms;
        const auto shown = names_in(country_placement(app));
        if (mode == Mode::semantic && selected && shown != shadow.selected)
            return false;
        const auto center = center_of(app.model_.camera);
        std::printf("move,%d,%.8f,%.8f,%s,%.3f,%.3f,%.3f,", sample.ms, center.lat_deg,
                    center.lon_deg, selected ? (elapsed_due ? "elapsed" : "full") : "attach",
                    1000.0 * (app.drag_label_placement_ms_ - old_placement_ms),
                    1000.0 * (app.drag_label_reattach_ms_ - old_reattach_ms),
                    mode == Mode::frames ? app.t_.drag_frame_ms.back() * 1000.0 : 0.0);
        print_names(shown);
        std::putchar(',');
        print_names(shadow.selected);
        std::putchar(',');
        print_names(shadow.fits_alone);
        std::putchar(',');
        print_names(shadow.front);
        std::putchar(',');
        print_names(shadow.fits_without_dots);
        std::putchar(',');
        print_names(shadow.fits_when_reattached);
        std::putchar('\n');
    }

    const auto previous_full = app.drag_label_placements_;
    const auto previous_attach = app.drag_label_reattaches_;
    const auto generation = app.model_.generation;
    const auto last_ms = base_ms + static_cast<std::uint64_t>(samples.back().ms);
    for (const auto elapsed : {kBackstopMs, static_cast<int>(kDragPauseMs),
                               static_cast<int>(kDragPauseMs + kRefineDelayMs)})
        app.apply(Tick{last_ms + static_cast<std::uint64_t>(elapsed)});
    while (app.runner_.active())
        app.refine_step();
    if (mode == Mode::frames)
        app.apply(Repaint{});
    if (app.model_.generation != generation || app.need_redraw_ ||
        app.drag_label_placements_ != previous_full ||
        app.drag_label_reattaches_ != previous_attach)
        return false;
    std::printf("pause,%d,,,none,0,0,0,,,,,,\n", release_ms);
    app.apply(PointerUp{base_ms + static_cast<std::uint64_t>(release_ms)});
    return !presentation_held(app.model_);
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 3)
        return 2;
    const std::string_view mode = argv[1], policy = argv[2];
    if ((mode != "semantic" && mode != "frames") ||
        (policy != "sticky" && policy != "cadence4" && policy != "backstop"))
        return 2;
    double lat = 0, lon = 0, radius = 0;
    int release_ms = 0;
    if (std::scanf("%lf,%lf,%lf,%d", &lat, &lon, &radius, &release_ms) != 4)
        return 2;
    Options options;
    options.width = 640;
    options.height = 480;
    options.drag_label_cadence = policy == "sticky" ? 1 : 4;
    const auto camera = make_camera({{lat, lon}, 0.0, radius, options.width, options.height});
    std::vector<Sample> samples;
    Sample sample{};
    int scanned = 0;
    while ((scanned = std::scanf("%d,%lf,%lf", &sample.ms, &sample.x, &sample.y)) == 3) {
        if (samples.size() >= 512 || sample.ms < 0 ||
            (!samples.empty() && sample.ms <= samples.back().ms))
            return 2;
        samples.push_back(sample);
    }
    if (scanned != EOF || !camera || samples.empty() || samples.front().ms != 0 ||
        release_ms - static_cast<std::int64_t>(samples.back().ms) < kDragPauseMs + kRefineDelayMs)
        return 2;

    const auto atlas = Atlas::parse(kEmbeddedAtlasData, kEmbeddedAtlasSize);
    const auto scene = atlas ? Scene::create(*atlas) : std::nullopt;
    ElevationPacks packs;
    if (!scene || !packs.initialize(kEmbeddedElevationData, kEmbeddedElevationSize) ||
        !packs.add_embedded(kEmbeddedFineElevationData, kEmbeddedFineElevationSize))
        return 2;
    Display* display = XOpenDisplay(nullptr);
    if (!display)
        return 2;
    bool ok = false;
    {
        App app(display, *scene, packs, options);
        std::puts("event,ms,lat,lon,work,full_us,attach_us,frame_us,shown,shadow,alone,front,no_"
                  "dots,attachable");
        ok = replay(app, *camera, samples, release_ms,
                    mode == "frames" ? Mode::frames : Mode::semantic, policy == "backstop");
    }
    XCloseDisplay(display);
    if (!ok)
        std::fprintf(stderr, "replay invariant failed\n");
    return ok ? 0 : 1;
}
