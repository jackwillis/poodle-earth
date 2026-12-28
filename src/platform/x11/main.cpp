// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// X11 front end: one window showing the globe. Sleeps until input or a one-shot wake, turns
// X events into Msgs, runs update(), and renders only when update() asks for a redraw.
//
//   poodle-earth --help | --version
//   poodle-earth [--atlas FILE] [--elevation FILE] [--size WxH] [--script TRACE [--exit-when-done]]
//             [--idle-seconds N] [--verify-pixels] [--stats] [--no-zoom-preview]
//             [--finish-refinement]
//
// Mouse: drag the left button to rotate, wheel to zoom. Keys: arrows rotate, + / - zoom, R reset,
// G / B toggle graticule / borders, N aligns north up, T switches between
// turntable and trackball dragging, S switches the terrain style, P opens the looks palette, D
// shades the night side, Esc or Q quits.
//
// --script feeds a recorded trace (see globe/trace.hpp) after the first exposure, rendering once
// per redraw the way interactive use would. --idle-seconds waits that long afterwards and reports
// CPU time used and frames drawn while idle. --stats prints a JSON timing summary.
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/cursorfont.h>
#include <X11/keysym.h>
#include <sys/resource.h>
#include <sys/select.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "build_revision.hpp"
#include "cli.hpp"
#include "clock.hpp"
#include "elevation_packs.hpp"
#include "find_window.hpp"
#include "frame_stats.hpp"
#include "globe/app.hpp"
#include "globe/atlas.hpp"
#include "globe/card_text.hpp"
#include "globe/controls.hpp"
#include "globe/embedded_atlas.hpp"
#include "globe/embedded_countries.hpp"
#include "globe/embedded_elevation.hpp"
#include "globe/embedded_landclasses.hpp"
#include "globe/embedded_places.hpp"
#include "globe/font_roles.hpp"
#include "globe/hover_name.hpp"
#include "globe/label_cache.hpp"
#include "globe/looks.hpp"
#include "globe/map_names.hpp"
#include "globe/moving_globe.hpp"
#include "globe/overlays.hpp"
#include "globe/places.hpp"
#include "globe/refine_runner.hpp"
#include "globe/shown_frame.hpp"
#include "globe/terrain.hpp"
#include "globe/trace.hpp"
#include "globe/trackball.hpp"
#include "globe/version.hpp"
#include "globe/zoom.hpp"
#include "info_window.hpp"
#include "label_ink.hpp"
#include "pixel_format.hpp"
#include "prefs_pane.hpp"
#include "retained_frame.hpp"
#include "role_fonts.hpp"
#include "style_window.hpp"
#include "trace_script.hpp"
#include "xlfd.hpp"

using namespace globe;

namespace {

struct Options {
    const char* atlas_path = nullptr;
    std::array<const char*, 3> elevation_paths{};
    unsigned elevation_count = 0;
    const char* script_path = nullptr;
    bool strict_script = false; // fail on a malformed trace line instead of skipping it (#274)
    int width = 420;
    int height = 440;
    bool exit_when_done = false;
    bool stats = false;
    bool verify_pixels = false;
    int idle_seconds = 0;
    bool no_zoom_preview = false;
    bool no_names = false; // start with country and city names off
    bool finish_refinement =
        false; // script: run each refinement to its end before the next message
    // #346 experiment: select drag-frame country names every N frames; reattach between.
    int drag_label_cadence = 4;
    // Experiment (docs/research/label-halos.md): the edge that keeps label text clear of the map.
    LabelStyle label_style = LabelStyle::shadow;
    bool label_masks = false;       // draw from masks the server keeps, not letter by letter
    bool label_mark_picked = false; // the picked name's colours are swapped
    bool country_capitals = false;
    // #25 experiment: colored globe while moving; texture width in texels (0: plain lines), and
    // the screen pixels that share one sample.
    int moving_width = 0, moving_step = 2;
};

struct Timings {
    std::vector<double> render_ms;
    std::vector<double> pack_ms;
    std::vector<double> present_ms;
    // Held-drag frames only: render, then the whole upload (pack, label placement or reattach,
    // XPutImage, label drawing, the copy to the window and XSync).
    std::vector<double> drag_frame_ms;
};

bool read_file(const char* path, std::vector<std::uint8_t>& out) {
    std::FILE* f = std::fopen(path, "rb");
    if (f == nullptr) {
        return false;
    }
    std::uint8_t buf[8192];
    std::size_t n = 0;
    out.clear();
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) {
        out.insert(out.end(), buf, buf + n);
    }
    std::fclose(f);
    return true;
}

double ms_since(std::uint64_t t0) {
    return static_cast<double>(monotonic_ns() - t0) / 1.0e6;
}

// The X error code seen while trap_error is installed: around a verification read-back
// (--verify-pixels) and the off-screen pixmap's allocation. Single thread.
static int g_trapped_error = 0;
static int trap_error(Display*, XErrorEvent* error) {
    g_trapped_error = error->error_code;
    return 0;
}

// One App per process: members stay grouped by role rather than packed by size (the analyzer's
// order would save 56 bytes).
class App {                   // NOLINT(clang-analyzer-optin.performance.Padding)
    friend struct ResizeTest; // X11 integration fixture; no runtime failure-injection switches.
  public:
    App(Display* dpy, const Scene& scene, ElevationPacks& packs, const Options& opt)
        : dpy_(dpy), scene_(scene), packs_(packs), opt_(opt),
          model_(initial_model(opt.width, opt.height)), fonts_(dpy), label_ink_(dpy), info_(dpy),
          styles_(dpy), prefs_pane_(dpy) {
        label_ink_.set_style(opt.label_style, opt.label_masks);
        packs_.register_levels(model_);
        places_ = Places::parse(kEmbeddedPlacesData, kEmbeddedPlacesSize);
        if (places_) {
            place_scene_ = PlaceScene::create(*places_);
            place_labels_ = places_->label_candidates();
            drawn_cities_.reserve(kMaxMapNames);
        }
        name_buffers_ = NameBuffers(places_ ? places_->count() : 0);
        countries_ = Countries::parse(kEmbeddedCountriesData, kEmbeddedCountriesSize);
        if (countries_) {
            country_scene_ = CountryScene::create(*countries_);
            country_labels_ = countries_->label_candidates();
            if (opt.country_capitals)
                capitalize_country_labels();
        }
        find_.emplace(dpy_, countries_ ? &*countries_ : nullptr, places_ ? &*places_ : nullptr);
        overlays_.attach(countries_ ? &*countries_ : nullptr,
                         country_scene_ ? &*country_scene_ : nullptr, places_ ? &*places_ : nullptr,
                         place_scene_ ? &*place_scene_ : nullptr);
        runner_.set_places(place_scene_ ? &*place_scene_ : nullptr);
        runner_.enable_preview(!opt.no_zoom_preview);
        country_names_ = city_names_ = !opt.no_names;
        if (opt.moving_width != 0) {
            const auto grid = Elevation::parse(kEmbeddedElevationData, kEmbeddedElevationSize);
            const auto classes =
                LandClasses::decode(kEmbeddedLandclassesData, kEmbeddedLandclassesSize);
            const auto width = static_cast<std::uint32_t>(opt.moving_width);
            if (grid)
                moving_globe_ =
                    MovingGlobe::create(*grid, classes ? &*classes : nullptr, width, width / 2);
            // Without it the drag shows plain lines, as it does by default.
            runner_.set_moving_globe(moving_globe_ ? &*moving_globe_ : nullptr, opt.moving_step);
        }
    }

    ~App() {
        for (auto cursor : cursors_)
            if (cursor)
                XFreeCursor(dpy_, cursor);
        if (toolbar_)
            XDestroyWindow(dpy_, toolbar_);
        if (image_ != nullptr) {
            XDestroyImage(image_);
        }
        if (canvas_ != 0)
            XFreePixmap(dpy_, canvas_);
        if (label_gc_)
            XFreeGC(dpy_, label_gc_);
        if (label_small_gc_)
            XFreeGC(dpy_, label_small_gc_);
        if (label_bold_gc_)
            XFreeGC(dpy_, label_bold_gc_);
        if (gc_ != nullptr) {
            XFreeGC(dpy_, gc_);
        }
        if (win_ != 0) {
            XDestroyWindow(dpy_, win_);
        }
    }

    bool init() {
        const int screen = DefaultScreen(dpy_);
        Visual* visual = DefaultVisual(dpy_, screen);
        if (visual->c_class != TrueColor && visual->c_class != DirectColor) {
            std::fprintf(stderr, "poodle-earth: default visual is not TrueColor/DirectColor\n");
            return false;
        }
        depth_ = DefaultDepth(dpy_, screen);
        visual_ = visual;
        win_ =
            XCreateSimpleWindow(dpy_, RootWindow(dpy_, screen), 0, 0,
                                static_cast<unsigned>(opt_.width + StyleWindow::kWidth),
                                static_cast<unsigned>(opt_.height), 0, 0, BlackPixel(dpy_, screen));
        XStoreName(dpy_, win_, "Poodle Earth");
        XSelectInput(dpy_, win_,
                     ExposureMask | StructureNotifyMask | ButtonPressMask | ButtonReleaseMask |
                         PointerMotionMask | KeyPressMask | EnterWindowMask | LeaveWindowMask |
                         FocusChangeMask);
        wm_delete_ = XInternAtom(dpy_, "WM_DELETE_WINDOW", False);
        XSetWMProtocols(dpy_, win_, &wm_delete_, 1);
        gc_ = XCreateGC(dpy_, win_, 0, nullptr);
        // Otherwise every copy from the pixmap queues a NoExpose event, which wakes the event loop.
        XSetGraphicsExposures(dpy_, gc_, False);
        if (XFontStruct* chrome = fonts_.font(FontRole::chrome))
            XSetFont(dpy_, gc_, chrome->fid); // the toolbar's text
        if (!opt_.verify_pixels && (!country_labels_.empty() || !place_labels_.empty()))
            load_label_fonts();
        if (!make_buffers(opt_.width, opt_.height)) {
            return false;
        }
        toolbar_ = XCreateSimpleWindow(dpy_, RootWindow(dpy_, screen), 0, opt_.height + 20,
                                       kToolbarWidth, kToolbarHeight + 56, 1,
                                       BlackPixel(dpy_, screen), WhitePixel(dpy_, screen));
        XStoreName(dpy_, toolbar_, "Poodle Earth tools");
        XSetTransientForHint(dpy_, toolbar_, win_);
        const Atom kind = XInternAtom(dpy_, "_NET_WM_WINDOW_TYPE_UTILITY", False);
        XChangeProperty(dpy_, toolbar_, XInternAtom(dpy_, "_NET_WM_WINDOW_TYPE", False), XA_ATOM,
                        32, PropModeReplace, reinterpret_cast<const unsigned char*>(&kind), 1);
        XSetWMProtocols(dpy_, toolbar_, &wm_delete_, 1);
        XSelectInput(dpy_, toolbar_, ExposureMask | ButtonPressMask | KeyPressMask);
        // Find (#393): a separate utility window, placed provisionally beside the toolbar (#148).
        if (find_) {
            find_->set_font(fonts_.font(FontRole::chrome));
            find_->attach(win_, wm_delete_, kToolbarWidth + 30, opt_.height + 20);
        }
        cursors_ = {XCreateFontCursor(dpy_, XC_left_ptr), XCreateFontCursor(dpy_, XC_hand2),
                    XCreateFontCursor(dpy_, XC_fleur), XCreateFontCursor(dpy_, XC_hand2)};
        XDefineCursor(dpy_, win_, cursors_[0]);
        // The sidebar: looks above, information below, both children of the one window.
        styles_.set_font(fonts_.font(FontRole::chrome));
        prefs_pane_.set_font(fonts_.font(FontRole::chrome));
        info_.set_fonts(fonts_.font(FontRole::card_heading), fonts_.font(FontRole::card_body));
        styles_.attach(win_, opt_.width, 0, looks_row(model_.terrain_style));
        prefs_pane_.attach(win_, opt_.width, StyleWindow::kHeight, model_.prefs);
        info_.attach(win_, opt_.width, kInfoTop, StyleWindow::kWidth,
                     std::max(48, opt_.height - kInfoTop));
        info_.show(nothing_selected_card());
        XMapWindow(dpy_, win_);
        XMapWindow(dpy_, toolbar_);
        return true;
    }

    int run() {
        if (script_active_ && !load_script()) {
            return 2;
        }
        apply(Tick{monotonic_ns() / 1000000ULL}); // establish the initial settle clock
        bool quit = false;
        while (!quit) {
            if (!wait_events()) {
                return 2;
            }
            // How long this turn keeps the loop from looking at input: the worst one bounds the
            // latency of any click or wheel step, refining or not.
            const std::uint64_t turn_start = monotonic_ns();
            const bool refining = runner_.active();
            XEvent ev;
            while (!quit && XPending(dpy_) > 0) {
                XNextEvent(dpy_, &ev);
                quit = handle(ev);
            }
            if (!quit && need_redraw_) {
                present();
                need_redraw_ = false;
            }
            // Mapping/configure and exposure can arrive on separate event-loop turns.
            // Dispatch scripts independently of whether this turn needed a new render.
            if (!quit && !script_started_ && first_expose_) {
                script_started_ = true;
                if (script_active_)
                    quit = play_script();
                if (!quit && opt_.exit_when_done)
                    quit = true;
                if (!quit && opt_.idle_seconds > 0) {
                    wait_idle();
                    quit = true;
                }
            }
            if (!quit)
                refine_step();
            if (!quit)
                update_hover();
            const double turn = ms_since(turn_start);
            max_turn_ms_ = std::max(max_turn_ms_, turn);
            if (refining)
                max_refine_turn_ms_ = std::max(max_refine_turn_ms_, turn);
        }
        return pixels_ok_ ? 0 : 3;
    }

    void set_script(bool active) { script_active_ = active; }

    void print_stats() {
        const Summary r = summarize(t_.render_ms.data(), t_.render_ms.size());
        const Summary p = summarize(t_.pack_ms.data(), t_.pack_ms.size());
        const Summary x = summarize(t_.present_ms.data(), t_.present_ms.size());
        std::printf("{\n  \"tool\": \"poodle-earth\",\n  \"viewport\": \"%dx%d\",\n",
                    model_.camera.width, model_.camera.height);
        std::printf("  \"visual_depth\": %d,\n  \"bits_per_pixel\": %d,\n", depth_,
                    format_.bits_per_pixel);
        std::printf("  \"masks\": \"%06x/%06x/%06x\",\n  \"msb_first\": %s,\n",
                    static_cast<unsigned>(format_.red_mask),
                    static_cast<unsigned>(format_.green_mask),
                    static_cast<unsigned>(format_.blue_mask), format_.msb_first ? "true" : "false");
        std::printf("  \"frames\": %zu,\n", t_.render_ms.size());
        std::printf("  \"wake_ticks\": %zu,\n  \"quality_stage\": %d,\n", wake_ticks_,
                    static_cast<int>(model_.stage));
        std::printf("  \"verified_frames\": %zu,\n", verified_frames_);
        std::printf("  \"verify_skipped\": %zu,\n", verify_skipped_);
        std::printf("  \"refine_bands\": %zu,\n  \"refine_work_ms\": %.4f,\n", refine_bands_,
                    refine_work_ms_);
        std::printf(
            "  \"refinement_jobs\": %u,\n  \"zoom_cache_valid\": %d,\n  \"zoom_previews\": %u,\n",
            refinement_jobs_, runner_.zoom().valid() ? 1 : 0, zoom_previews_);
        std::printf("  \"max_turn_ms\": %.3f,\n  \"max_refine_turn_ms\": %.3f,\n", max_turn_ms_,
                    max_refine_turn_ms_);
        std::printf("  \"presentations\": %zu,\n  \"offscreen_picture\": %s,\n",
                    t_.present_ms.size(), canvas_ != 0 ? "true" : "false");
        std::printf("  \"elevation_pack_count\": %u,\n  \"terrain_cache_bytes\": %zu,\n",
                    packs_.count(), packs_.bytes());
        std::printf("  \"terrain_refusals\": %u,\n", terrain_refusals_);
        std::printf("  \"toolbar_commands\": %zu,\n  \"cursor_changes\": %zu,\n", toolbar_commands_,
                    cursor_changes_);
        std::printf("  \"label_font\": \"%.*s\",\n  \"label_bold\": %s,\n  \"label_small\": %s,\n",
                    static_cast<int>(label_family_.size()), label_family_.data(),
                    label_bold_font_ ? "true" : "false", label_small_font_ ? "true" : "false");
        std::printf("  \"label_placements\": %zu,\n  \"labels_drawn\": %zu,\n"
                    "  \"labels_erased\": %zu,\n  \"label_erase_passes\": %zu,\n"
                    "  \"release_to_names_ms\": %.3f,\n",
                    label_placements_, labels_drawn_, labels_erased_, label_erase_passes_,
                    release_to_names_ms_);
        std::printf("  \"drag_label_placements\": %zu,\n"
                    "  \"drag_label_placement_ms\": %.4f,\n"
                    "  \"drag_label_draws\": %zu,\n  \"drag_label_draw_ms\": %.4f,\n",
                    drag_label_placements_, drag_label_placement_ms_, drag_label_draws_,
                    drag_label_draw_ms_);
        std::printf("  \"drag_label_cadence\": %d,\n  \"drag_label_reattaches\": %zu,\n"
                    "  \"drag_label_reattach_ms\": %.4f,\n",
                    opt_.drag_label_cadence, drag_label_reattaches_, drag_label_reattach_ms_);
        const auto style = kLabelStyleNames[static_cast<std::size_t>(label_ink_.style())];
        std::printf("  \"label_style\": \"%.*s\",\n  \"label_requests\": %zu,\n"
                    "  \"label_mask_hits\": %zu,\n  \"label_mask_misses\": %zu,\n"
                    "  \"label_mask_evictions\": %zu,\n  \"label_mask_peak_bytes\": %zu,\n"
                    "  \"label_masks_refused\": %s,\n  \"labels_drawn_directly\": %zu,\n",
                    static_cast<int>(style.size()), style.data(), label_requests_,
                    label_ink_.hits(), label_ink_.misses(), label_ink_.evictions(),
                    label_ink_.peak_bytes(), label_ink_.refused() ? "true" : "false",
                    label_ink_.direct());
        print_summary("drag_frame_ms", summarize(t_.drag_frame_ms.data(), t_.drag_frame_ms.size()),
                      false);
        std::printf("  \"info_cards\": %zu,\n  \"info_scrolls\": %zu,\n", info_cards_,
                    info_.scrolls());
        std::printf("  \"tooltips_shown\": %zu,\n  \"tooltips_suppressed\": %zu,\n"
                    "  \"tooltip_clears\": %zu,\n  \"tooltip_names\": [",
                    tooltips_shown_, tooltips_suppressed_, tooltip_clears_);
        for (std::size_t i = 0; i < tooltip_names_.size(); ++i) {
            std::printf(i ? ", \"" : "\"");
            for (const char c : tooltip_names_[i]) // names are printable ASCII (Places::parse)
                std::printf(c == '"' || c == '\\' ? "\\%c" : "%c", c);
            std::printf("\"");
        }
        std::printf("],\n");
        std::printf("  \"terrain_style\": %u,\n", static_cast<unsigned>(model_.terrain_style));
        std::printf("  \"units\": %u,\n", static_cast<unsigned>(model_.prefs.units));
        print_summary("render_ms", r, false);
        print_summary("pack_ms", p, false);
        print_summary("present_ms", x, false);
        if (opt_.idle_seconds > 0) {
            std::printf(
                "  \"idle_seconds\": %d,\n  \"idle_cpu_ms\": %.3f,\n  \"idle_frames\": %zu,\n",
                opt_.idle_seconds, idle_cpu_ms_, idle_frames_);
        }
        std::printf(
            "  \"limits\": \"present_ms is XPutImage, the names, the copy to the window and an "
            "XSync round trip, which bounds "
            "submission to the X server but is not scanout or vsync; with Xvfb it times a "
            "software server\"\n}\n");
    }

  private:
    static void print_summary(const char* name, const Summary& s, bool last) {
        std::printf("  \"%s\": {\"count\": %zu, \"min\": %.4f, \"mean\": %.4f, \"p50\": %.4f, "
                    "\"p95\": %.4f, \"max\": %.4f}%s\n",
                    name, s.count, s.min, s.mean, s.p50, s.p95, s.max, last ? "" : ",");
    }

    bool make_buffers(int w, int h) {
        auto fb = Framebuffer::create(w, h);
        if (!fb) {
            return false;
        }
        XImage* img =
            XCreateImage(dpy_, visual_, static_cast<unsigned>(depth_), ZPixmap, 0, nullptr,
                         static_cast<unsigned>(w), static_cast<unsigned>(h), 32, 0);
        if (img == nullptr) {
            return false;
        }
        img->data = static_cast<char*>(std::malloc(static_cast<std::size_t>(img->bytes_per_line) *
                                                   static_cast<std::size_t>(h)));
        if (img->data == nullptr) {
            XDestroyImage(img);
            return false;
        }
        // The image is authoritative for the layout the server wants.
        const PixelFormat format = {img->bits_per_pixel, static_cast<std::uint32_t>(img->red_mask),
                                    static_cast<std::uint32_t>(img->green_mask),
                                    static_cast<std::uint32_t>(img->blue_mask),
                                    img->byte_order == MSBFirst};
        if (!pixel_format_supported(format)) {
            std::fprintf(
                stderr,
                "poodle-earth: unsupported pixel layout (%d bpp, masks %06lx/%06lx/%06lx)\n",
                img->bits_per_pixel, img->red_mask, img->green_mask, img->blue_mask);
            XDestroyImage(img);
            return false;
        }
        // Every candidate allocation succeeded. Stop old continuations before releasing any
        // storage they could use; failure above leaves both the job and the accepted view intact.
        runner_.cancel(nullptr, model_.camera);
        if (image_ != nullptr) {
            XDestroyImage(image_);
        }
        image_ = img;
        fb_.emplace(std::move(*fb));
        format_ = format;
        shown_frame_ = nullptr;
        frame_valid_ = false; // the new buffers are blank until the next render
        make_canvas(w, h);
        return true;
    }

    // The off-screen pixmap where the globe and its names are put together (#457). It is the X
    // server's memory, one window's worth. A server that refuses it costs only the off-screen step:
    // pictures are then drawn on the window as before, names after the globe, so the size is still
    // accepted. The next size asks again.
    void make_canvas(int w, int h) {
        if (canvas_ != 0)
            XFreePixmap(dpy_, canvas_); // first, so the server never holds two
        XSync(dpy_, False);             // earlier errors are not this request's
        g_trapped_error = 0;
        const auto previous = XSetErrorHandler(trap_error);
        canvas_ = XCreatePixmap(dpy_, win_, static_cast<unsigned>(w), static_cast<unsigned>(h),
                                static_cast<unsigned>(depth_));
        XSync(dpy_, False); // a refusal arrives as an error event, not as a return value
        XSetErrorHandler(previous);
        if (g_trapped_error != 0)
            canvas_ = 0;
    }
    // Where the globe and its names are drawn.
    Drawable picture() const { return canvas_ != 0 ? canvas_ : win_; }
    // Shows rows [first_row, end_row) of the finished picture, in one request.
    void show_picture(int first_row, int end_row) {
        if (canvas_ != 0)
            XCopyArea(dpy_, canvas_, win_, gc_, 0, first_row, static_cast<unsigned>(image_->width),
                      static_cast<unsigned>(end_row - first_row), 0, first_row);
    }

    bool load_script() {
        std::vector<std::uint8_t> bytes;
        if (!read_file(opt_.script_path, bytes)) {
            std::fprintf(stderr, "poodle-earth: cannot read %s\n", opt_.script_path);
            return false;
        }
        const std::string text(bytes.begin(), bytes.end());
        const TraceLoad load = load_trace(text, script_, opt_.strict_script);
        if (!load.ok) {
            std::fprintf(stderr, "poodle-earth: %s:%zu: not a trace message: %.*s\n",
                         opt_.script_path, load.bad_line, static_cast<int>(load.bad_text.size()),
                         load.bad_text.data());
            return false;
        }
        return true;
    }

    // The core decides when (a plain click that was not the first half of a double click).
    void pick_at(ScreenPoint at) {
        const auto result = overlays_.click(model_.camera, at, model_.selection, info_.card());
        if (const auto card = overlays_.take_card()) {
            help_shown_ = false;
            info_.show(*card);
            // The selected card already uses the single release UI language.
            ++info_cards_;
        }
        if (result.picked)
            apply(PickResolved{*result.picked}); // shows the frame again when the selection changed
        if (result.measured)
            reshow();
    }
    void open_find() {
        if (find_)
            find_->open();
    }
    // A Find result (#393): its card, then FindChosen, which selects it and turns the globe to
    // centre it at the current zoom. Interim: no Back history yet (docs/design/find-index.md).
    bool choose_found(Selection chosen, std::uint64_t now) {
        const Countries* countries = countries_ ? &*countries_ : nullptr;
        const Places* places = places_ ? &*places_ : nullptr;
        if (chosen.kind == Selection::Kind::Country && countries)
            info_.show(country_card(*countries, chosen.index, find_card_lines_));
        else if (chosen.kind == Selection::Kind::Place && places)
            info_.show(place_card(*places, chosen.index, find_card_lines_));
        else
            return false;
        help_shown_ = false;
        ++info_cards_;
        ++finds_chosen_;
        return apply(FindChosen{now, chosen, find_anchor(chosen, countries, places)});
    }
    // Shows the current frame again (an overlay or the names changed); no render, no refine.
    // While a drag holds presentation the setting is kept and the frame marked ahead, so the
    // approved image stays on screen and release publishes the change (#263).
    void reshow() {
        switch (retained_reshow(presentation_held(model_), need_redraw_)) {
        case RetainedReshow::Defer:
            upload_dirty_ = true;
            break;
        case RetainedReshow::AwaitRedraw:
            break;
        case RetainedReshow::Convert:
            if (frame_valid_ && fb_)
                upload(0, fb_->height());
            break;
        }
    }
    bool apply(const Msg& msg) {
        // Repaint is a presentation request. Keep the cached frame and any in-flight job. While a
        // drag holds presentation, the frame being refined is not approved: show the packed image
        // from the last upload again instead of converting the live frame over it.
        if (std::holds_alternative<Repaint>(msg)) {
            if (need_redraw_ || !fb_)
                return false; // the pending render presents
            switch (retained_repaint(presentation_held(model_), true, frame_valid_)) {
            case RetainedRepaint::Convert:
                upload(0, fb_->height());
                break;
            case RetainedRepaint::Replay:
                resend();
                break;
            case RetainedRepaint::LeaveBackground:
                break;
            }
            return false;
        }
        const auto old_generation = model_.generation;
        const auto old_stage = model_.stage;
        const auto selection = model_.selection;
        const bool pointer_up = std::holds_alternative<PointerUp>(msg);
        const bool was_held = presentation_held(model_);
        const Camera old_camera = model_.camera;
        const bool names_up = labels_shown_ && released_names_.up(model_, placed_generation());
        const bool release_drag_labels =
            pointer_up && country_labels_during_drag(model_) && labels_wanted();
        if (pointer_up && model_.dragging && model_.drag_active) {
            release_ns_ = monotonic_ns(); // for release_to_names_ms in --stats
            names_after_release_ = true;
        }
        Effects fx = update(model_, msg);
        released_names_.redrawn(model_, old_camera, old_generation, names_up);
        if (model_.generation != old_generation) {
            runner_.cancel(fb_ ? &*fb_ : nullptr, model_.camera);
            if (old_stage == QualityStage::Refine)
                fx.redraw = true;
        }
        if (fx.refine) {
            ++refinement_jobs_;
            next_upload_ms_ = 0;
            // A held drag keeps its mark: a deferred overlay is still ahead of the approved image.
            if (!presentation_held(model_))
                upload_dirty_ = false;
            if (!runner_.start(model_, fb_ ? &*fb_ : nullptr, packs_.for_model(model_)) &&
                terrain_refusals_++ == 0) {
                // A wiring fault, not a user error: the globe keeps its frame until the next input.
                std::fprintf(stderr, "poodle-earth: elevation pack does not match the registered "
                                     "grid; terrain not refined (#266)\n");
            }
        }
        if (fx.redraw && (std::holds_alternative<Resize>(msg) ||
                          std::holds_alternative<RegisterElevation>(msg))) {
            fx.wake_after_ms = update(model_, Tick{monotonic_ns() / 1000000ULL}).wake_after_ms;
        }
        need_redraw_ |= fx.redraw;
        // The highlight or pointer follows the Model's selection, also from a replayed pick. A Find
        // choice can turn the globe too: then the working frame still shows the old view, and the
        // render that is owed brings the highlight.
        if (model_.selection != selection)
            reshow();
        if (pointer_up) {
            // The drag's country names stay up until the released view's labels are ready (#396).
            released_names_.released(model_, release_drag_labels && placement_.countries != 0);
            // The approved image carries the drag's names, so it no longer fits the released view.
            if (release_drag_labels)
                upload_dirty_ = true;
            // Work withheld while the button was down (refinement, finished or not, and deferred
            // overlays or names): show it now, unless the release owes a render.
            if (fb_ && retained_publish_on_release(was_held, model_.stage == QualityStage::Moving,
                                                   upload_dirty_, need_redraw_, frame_valid_))
                upload(0, fb_->height());
        }
        if (fx.present_only) {
            // Expose or update: show the pixels we already have; render only if there are none.
            if (frame_valid_)
                resend();
            else
                need_redraw_ = true;
        }
        if (fx.pick)
            pick_at(fx.pick_at);
        if (fx.wake_after_ms != 0) {
            wake_at_ms_ = monotonic_ns() / 1000000ULL + fx.wake_after_ms;
        }
        styles_.set_current(model_.terrain_style == TerrainStyle::Map ? 0 : 1);
        follow_preferences();
        if (std::holds_alternative<Resize>(msg))
            layout_sidebar();
        if (toolbar_ && std::holds_alternative<Resize>(msg))
            XMoveWindow(dpy_, toolbar_, 0, model_.camera.height + 20);
        if (toolbar_ && toolbar_state(model_) != toolbar_cache_)
            draw_toolbar();
        update_cursor();
        return fx.quit;
    }

    // Units are the Model's: the card and pane follow them.
    void follow_preferences() {
        if (model_.prefs == shown_prefs_)
            return;
        shown_prefs_ = model_.prefs;
        overlays_.set_preferences(model_.prefs);
        if (const auto card = overlays_.take_card()) {
            help_shown_ = false;
            info_.show(*card); // a finished measurement follows the units
        }
        reshow(); // and so does the scale on the map
        prefs_pane_.sync(model_.prefs);
    }
    // The sidebar sits to the right of the globe pane and follows its size.
    void layout_sidebar() {
        styles_.place(model_.camera.width, 0);
        prefs_pane_.place(model_.camera.width, StyleWindow::kHeight);
        info_.place(model_.camera.width, kInfoTop, StyleWindow::kWidth,
                    std::max(48, model_.camera.height - kInfoTop));
    }

    // One frame per redraw request, exactly as interactive use would draw them.
    bool play_script() {
        for (const Msg& msg : script_) {
            if (const auto* r = std::get_if<Resize>(&msg)) {
                if ((r->width != model_.camera.width || r->height != model_.camera.height) &&
                    !make_buffers(r->width, r->height))
                    continue; // same refusal contract as ConfigureNotify: keep the accepted view
            }
            if (apply(msg)) {
                return true;
            }
            if (need_redraw_) {
                if (const auto* r = std::get_if<Resize>(&msg)) {
                    (void)r;
                    XResizeWindow(dpy_, win_,
                                  static_cast<unsigned>(model_.camera.width + StyleWindow::kWidth),
                                  static_cast<unsigned>(model_.camera.height));
                }
                present();
                need_redraw_ = false;
            }
            while (opt_.finish_refinement && runner_.active())
                refine_step();
        }
        return false;
    }

    // Sleep until input, one requested wake, or a measurement deadline. No periodic polling.
    bool wait_events(std::uint64_t end_ms = 0) {
        if (XPending(dpy_) > 0 || runner_.active()) {
            return true;
        }
        const std::uint64_t now = monotonic_ns() / 1000000ULL;
        std::uint64_t deadline = wake_at_ms_;
        if (const auto due = hover_.due_ms(); due && (deadline == 0 || *due < deadline))
            deadline = *due; // a tooltip dwell, not a Msg: it never reaches update()
        if (end_ms != 0 && (deadline == 0 || end_ms < deadline)) {
            deadline = end_ms;
        }
        timeval tv{};
        if (deadline != 0 && deadline > now) {
            const std::uint64_t delay = deadline - now;
            tv.tv_sec = static_cast<long>(delay / 1000);
            tv.tv_usec = static_cast<long>((delay % 1000) * 1000);
        }
        fd_set set;
        FD_ZERO(&set);
        const int fd = ConnectionNumber(dpy_);
        FD_SET(fd, &set);
        const int ready = select(fd + 1, &set, nullptr, nullptr, deadline == 0 ? nullptr : &tv);
        if (ready < 0 && errno != EINTR) {
            std::perror("poodle-earth: select");
            return false;
        }
        const std::uint64_t after = monotonic_ns() / 1000000ULL;
        if (ready == 0 && wake_at_ms_ != 0 && after >= wake_at_ms_) {
            wake_at_ms_ = 0; // consume before update requests the next one-shot wake
            ++wake_ticks_;
            apply(Tick{after});
        }
        return true;
    }

    void wait_idle() {
        // Finish scripted resize/expose events before starting the quiet-idle measurement.
        // XPending includes events already buffered by XSync, which select alone cannot see.
        XSync(dpy_, False);
        while (XPending(dpy_) > 0) {
            XEvent ev;
            XNextEvent(dpy_, &ev);
            if (handle(ev)) {
                return;
            }
        }
        if (need_redraw_) {
            present();
            need_redraw_ = false;
        }
        finish_settling();
        rusage a{};
        getrusage(RUSAGE_SELF, &a);
        const std::size_t frames0 = t_.render_ms.size();
        const std::uint64_t t0 = monotonic_ns();
        const std::uint64_t end_ms =
            t0 / 1000000ULL + static_cast<std::uint64_t>(opt_.idle_seconds) * 1000;
        while (monotonic_ns() / 1000000ULL < end_ms) {
            if (!wait_events(end_ms)) {
                break;
            }
            while (XPending(dpy_) > 0) {
                XEvent ev;
                XNextEvent(dpy_, &ev);
                if (handle(ev)) {
                    return;
                }
            }
            if (need_redraw_) {
                present();
                need_redraw_ = false;
            }
        }
        rusage b{};
        getrusage(RUSAGE_SELF, &b);
        const auto us = [](const rusage& r) {
            return static_cast<double>(r.ru_utime.tv_sec + r.ru_stime.tv_sec) * 1.0e6 +
                   static_cast<double>(r.ru_utime.tv_usec + r.ru_stime.tv_usec);
        };
        idle_cpu_ms_ = (us(b) - us(a)) / 1000.0;
        idle_frames_ = t_.render_ms.size() - frames0;
    }

    // Test mode leaves native label fonts unloaded. Read the actual window and use the generic
    // converter as the oracle so an optimized packing error cannot cancel out.
    bool verify_window() {
        if (!fb_) {
            return false;
        }
        // What the window should hold: the frame as last shown, overlays and progress bar included.
        const Framebuffer& fb = shown_frame_ != nullptr ? *shown_frame_ : *fb_;
        // A window manager can shrink a new window before its ConfigureNotify reaches us (#358).
        // Reading a rectangle larger than the window is a BadMatch, so such a frame is skipped and
        // counted, not compared; the next frame at the accepted size is verified as usual.
        XWindowAttributes attributes{};
        if (!XGetWindowAttributes(dpy_, win_, &attributes) || attributes.map_state != IsViewable ||
            attributes.width < fb.width() || attributes.height < fb.height()) {
            ++verify_skipped_;
            return true;
        }
        // The size can still change between that query and the read; trap the error instead of
        // letting Xlib's default handler end the process.
        XImage* actual = nullptr;
        {
            XSync(dpy_, False);
            g_trapped_error = 0;
            const auto previous = XSetErrorHandler(trap_error);
            actual = XGetImage(dpy_, win_, 0, 0, static_cast<unsigned>(fb.width()),
                               static_cast<unsigned>(fb.height()), AllPlanes, ZPixmap);
            XSync(dpy_, False);
            XSetErrorHandler(previous);
        }
        if (actual == nullptr && g_trapped_error == BadMatch) {
            ++verify_skipped_;
            return true;
        }
        if (actual == nullptr) {
            std::fprintf(stderr, "poodle-earth: XGetImage failed\n");
            return false;
        }
        const std::size_t stride = pixel_row_bytes(format_, fb.width());
        std::vector<std::uint8_t> expected(stride * static_cast<std::size_t>(fb.height()));
        if (!convert_pixels_generic(fb, format_, expected.data(), stride)) {
            XDestroyImage(actual);
            return false;
        }
        const unsigned long mask = format_.red_mask | format_.green_mask | format_.blue_mask;
        const int bytes = format_.bits_per_pixel / 8;
        bool ok = true;
        for (int y = 0; y < fb.height() && ok; ++y) {
            for (int x = 0; x < fb.width(); ++x) {
                const std::uint8_t* p = expected.data() + static_cast<std::size_t>(y) * stride +
                                        static_cast<std::size_t>(x) * bytes;
                unsigned long want = 0;
                for (int k = 0; k < bytes; ++k) {
                    const int shift = 8 * (format_.msb_first ? bytes - 1 - k : k);
                    want |= static_cast<unsigned long>(p[k]) << shift;
                }
                const unsigned long got = XGetPixel(actual, x, y) & mask;
                if (got != want) {
                    std::fprintf(stderr,
                                 "poodle-earth: pixel mismatch at %d,%d: got %lx expected %lx\n", x,
                                 y, got, want);
                    ok = false;
                    break;
                }
            }
        }
        XDestroyImage(actual);
        if (ok) {
            ++verified_frames_;
        }
        return ok;
    }

    void refine_step() {
        if (!fb_ || !runner_.active())
            return;
        const std::uint64_t t = monotonic_ns();
        const auto step = runner_.step(*fb_, model_);
        refine_work_ms_ += ms_since(t);
        if (step.band_ready) {
            ++refine_bands_;
            present_refine(step.first_row, step.end_row);
        }
        // An aborted job leaves its frame unfinished: neither show it nor report it (#268).
        const auto outcome = runner_.take_outcome();
        if (!outcome || !outcome->finished())
            return;
        if ((upload_dirty_ || shown_quick_ || bar_shown_) && fb_ && !presentation_held(model_)) {
            upload(0, fb_->height()); // the last throttled frame is always shown
        }
        apply(RefinementFinished{outcome->generation, outcome->level});
        // a successor owns a fresh continuation and its own pacing
    }

    // Showing a frame costs time (pack plus upload, a lot on a slow machine or a remote display),
    // so a refinement frame is shown only when the last upload took under a quarter of the time
    // since it started. Skipped frames are caught up by the next shown one.
    void present_refine(int first, int end) {
        const std::uint64_t start = monotonic_ns() / 1000000ULL;
        if (presentation_held(model_) || start < next_upload_ms_) {
            upload_dirty_ = true;
            return;
        }
        upload(first, end); // clears the mark, or keeps it if the frame could not be shown
        next_upload_ms_ = start + 4 * (monotonic_ns() / 1000000ULL - start);
    }

    void finish_settling() {
        // Measurement begins only after requested settling/refinement completes. While drawing,
        // return to X event handling after every bounded work step, just like the main loop.
        while (wake_at_ms_ != 0 || runner_.active()) {
            if (!wait_events())
                return;
            const std::uint64_t turn_start = monotonic_ns();
            const bool refining = runner_.active();
            while (XPending(dpy_) > 0) {
                XEvent ev;
                XNextEvent(dpy_, &ev);
                if (handle(ev))
                    return;
            }
            if (need_redraw_) {
                present();
                need_redraw_ = false;
            }
            refine_step();
            const double turn = ms_since(turn_start);
            max_turn_ms_ = std::max(max_turn_ms_, turn);
            if (refining)
                max_refine_turn_ms_ = std::max(max_refine_turn_ms_, turn);
        }
    }

    void present() {
        if (!fb_ || image_ == nullptr) {
            return;
        }
        Framebuffer& fb = *fb_;
        std::uint64_t t = monotonic_ns();
        const std::uint64_t frame_start = t;
        if (runner_.render_moving(fb, model_, packs_.for_model(model_)))
            ++zoom_previews_;
        t_.render_ms.push_back(ms_since(t));
        frame_valid_ = true;
        upload(0, fb.height());
        if (presentation_held(model_))
            t_.drag_frame_ms.push_back(ms_since(frame_start));
    }

    LabelPlacementKey label_key() const {
        const bool countries = country_labels_enabled();
        const bool cities = city_labels_enabled();
        return label_placement_key(model_, countries, cities, label_fonts_rev_);
    }
    // Experiment: country names in capitals. The new text is kept for the whole run.
    void capitalize_country_labels() {
        std::size_t total = 0;
        for (const auto& label : country_labels_)
            total += label.text.size();
        capitals_.reserve(total); // views into it must not move
        for (auto& label : country_labels_) {
            const auto at = capitals_.size();
            for (const char c : label.text)
                capitals_ += c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c;
            label.text = std::string_view(capitals_).substr(at);
        }
    }
    bool country_labels_enabled() const {
        return country_names_ && !country_labels_.empty() &&
               (labels_ready(model_) || country_labels_during_drag(model_));
    }
    bool city_labels_enabled() const {
        return city_names_ && !place_labels_.empty() && labels_ready(model_);
    }
    // The cached placement still fits the view until its labels are ready: the released drag's
    // country names (#396), or all the names of a view that is only being redrawn. It is drawn as
    // it is, never placed again under the new generation.
    bool keeping_released_names() const {
        return released_names_.keep(model_) &&
               placement_.still_wanted(country_names_, city_names_, label_fonts_rev_);
    }
    std::optional<std::uint64_t> placed_generation() const {
        return placement_.key ? std::optional(placement_.key->generation) : std::nullopt;
    }
    // Places the map labels for the current view into placed_labels_, unless the cached placement
    // already has this key (#256). Returns true when it placed. Placement never reads terrain, so
    // refinement steps, Expose and tooltip clears reuse the cached labels.
    bool place_map_labels() {
        const auto key = label_key();
        if (placement_.valid_for(key) || keeping_released_names())
            return false;
        const bool dragging = country_labels_during_drag(model_);
        const std::uint64_t place_start = dragging ? monotonic_ns() : 0;
        // Cadence experiment (#346): between selections, the names chosen last follow the globe.
        if (dragging && placement_in_drag_ && placement_.key &&
            same_label_inputs(*placement_.key, key) && placement_.large_cities == 0 &&
            placement_.small_cities == 0 &&
            !drag_selection_due(drag_frames_since_selection_,
                                static_cast<unsigned>(opt_.drag_label_cadence))) {
            const std::span<PlacedLabel> countries =
                std::span<PlacedLabel>(placed_labels_).first(placement_.countries);
            placement_.countries =
                reattach_labels(label_camera_, model_.camera, country_labels_, countries);
            placement_.key = key;
            label_camera_ = model_.camera;
            ++drag_frames_since_selection_;
            ++drag_label_reattaches_;
            drag_label_reattach_ms_ += ms_since(place_start);
            return true;
        }
        // During a held drag, the country names the previous frame showed are placed first, so a
        // name keeps its place instead of flickering as neighbours, dots and the cap shift (#346).
        const std::size_t kept =
            dragging ? previous_country_candidates(placement_, placed_labels_, kept_countries_) : 0;
        placement_.clear();
        drawn_cities_.clear();
        struct Face {
            XFontStruct* font;
            int edge; // drawn left of and above the letters
        };
        const auto measure = [](void* context, std::string_view text,
                                LabelRole) -> std::optional<LabelMetrics> {
            const Face& face = *static_cast<const Face*>(context);
            int direction, ascent, descent;
            XCharStruct bounds{};
            XTextExtents(face.font, text.data(), static_cast<int>(text.size()), &direction, &ascent,
                         &descent, &bounds);
            return LabelMetrics{bounds.lbearing - face.edge, bounds.rbearing + 1,
                                bounds.ascent + face.edge, bounds.descent + 1};
        };
        struct Faces {
            const App& app;
            Face face;
        } faces{*this, {label_font_, leading_edge(label_ink_.style())}};
        const auto use_face = [](void* context, NameFace face) -> void* {
            Faces& f = *static_cast<Faces*>(context);
            f.face.font =
                face == NameFace::country && f.app.label_bold_font_       ? f.app.label_bold_font_
                : face == NameFace::small_city && f.app.label_small_font_ ? f.app.label_small_font_
                                                                          : f.app.label_font_;
            return &f.face;
        };
        const NameSources sources{country_labels_, places_ ? &*places_ : nullptr, place_labels_,
                                  place_scene_ ? &*place_scene_ : nullptr};
        placement_ = place_map_names(model_.camera, sources, selected_place(model_.selection),
                                     {.countries = country_labels_enabled(),
                                      .cities = city_labels_enabled(),
                                      .reserve_cities = city_names_ && dragging},
                                     {use_face, &faces, measure},
                                     std::span<const std::size_t>(kept_countries_).first(kept),
                                     name_buffers_, placed_labels_);
        note_drawn_cities(
            place_labels_,
            std::span<const PlacedLabel>(placed_labels_)
                .subspan(placement_.countries, placement_.large_cities + placement_.small_cities),
            drawn_cities_);
        placement_.key = key;
        label_camera_ = model_.camera;
        placement_in_drag_ = dragging;
        drag_frames_since_selection_ = 0;
        ++label_placements_;
        if (dragging) {
            ++drag_label_placements_;
            drag_label_placement_ms_ += ms_since(place_start);
        }
        return true;
    }

    // Draws the cached labels whose boxes meet rows [first_row, end_row), or all of them with
    // `all`, over the globe in picture(): countries, then large cities, then the rest.
    void draw_map_labels(int first_row, int end_row, bool all) {
        const bool dragging = country_labels_during_drag(model_);
        const std::uint64_t draw_start = dragging ? monotonic_ns() : 0;
        const int screen = DefaultScreen(dpy_);
        std::size_t drawn = 0;
        const std::size_t requests = NextRequest(dpy_);
        const auto draw = [&](GC gc, XFontStruct* font, std::span<const PlacedLabel> labels,
                              std::span<const LabelCandidate> source,
                              std::optional<std::uint32_t> picked) {
            for (const auto& label : labels) {
                if (!all && !label_meets_rows(label.box, first_row, end_row))
                    continue;
                ++drawn;
                const bool swapped = opt_.label_mark_picked && picked && *picked == label.candidate;
                std::array<LabelRun, kMaxLabelLines> runs;
                const auto n = label_runs(label, source[label.candidate].text, runs);
                for (std::size_t i = 0; i < n; ++i)
                    label_ink_.draw(picture(), gc, font, runs[i].text, runs[i].x, runs[i].y,
                                    BlackPixel(dpy_, screen), WhitePixel(dpy_, screen), swapped);
            }
        };
        const std::span<const PlacedLabel> placed(placed_labels_);
        const auto large_at = placement_.countries;
        const auto small_at = large_at + placement_.large_cities;
        const auto city = selected_place(model_.selection);
        const bool bold = label_bold_gc_ != nullptr, small = label_small_gc_ != nullptr;
        draw(bold ? label_bold_gc_ : label_gc_, bold ? label_bold_font_ : label_font_,
             placed.first(placement_.countries), country_labels_,
             focused_country(model_.selection));
        draw(label_gc_, label_font_, placed.subspan(large_at, placement_.large_cities),
             place_labels_, city);
        draw(small ? label_small_gc_ : label_gc_, small ? label_small_font_ : label_font_,
             placed.subspan(small_at, placement_.small_cities), place_labels_, city);
        label_requests_ += NextRequest(dpy_) - requests;
        labels_drawn_ += drawn;
        if (dragging) {
            ++drag_label_draws_;
            drag_label_draw_ms_ += ms_since(draw_start);
        }
        if (drawn != 0 && names_after_release_) {
            names_after_release_ = false;
            release_to_names_ms_ = ms_since(release_ns_);
        }
    }
    // Counts the labels in the picture that new globe pixels in rows [first_row, end_row) cover.
    void count_label_erasures(int first_row, int end_row) {
        if (!labels_shown_ || !placement_.key)
            return;
        const auto total = placement_.countries + placement_.large_cities + placement_.small_cities;
        std::size_t covered = 0;
        for (std::size_t i = 0; i < total; ++i)
            covered += label_meets_rows(placed_labels_[i].box, first_row, end_row) ? 1 : 0;
        labels_erased_ += covered;
        label_erase_passes_ += covered != 0 ? 1 : 0;
    }
    bool labels_wanted() const {
        return (country_labels_enabled() || city_labels_enabled() || keeping_released_names()) &&
               label_gc_;
    }

    // The map-label fonts, from the role table (see RoleFonts). The bold and 10-pixel faces exist
    // only if the family that gave the plain face has them; otherwise the labels use the plain
    // face.
    void load_label_fonts() {
        label_font_ = fonts_.font(FontRole::city_large);
        if (!label_font_)
            return;
        label_family_ = fonts_.family();
        XGCValues values{};
        values.font = label_font_->fid;
        label_gc_ = XCreateGC(dpy_, win_, GCFont, &values);
        label_bold_font_ = fonts_.font(FontRole::country_name);
        if (label_bold_font_) {
            values.font = label_bold_font_->fid;
            label_bold_gc_ = XCreateGC(dpy_, win_, GCFont, &values);
        }
        label_small_font_ = fonts_.font(FontRole::city_small);
        if (label_small_font_) {
            values.font = label_small_font_->fid;
            label_small_gc_ = XCreateGC(dpy_, win_, GCFont, &values);
        }
        ++label_fonts_rev_; // new faces measure differently: place again
    }

    // Shows the already packed image again, without rendering or converting.
    void resend() {
        if (!fb_ || image_ == nullptr)
            return;
        const Framebuffer& fb = *fb_;
        const std::uint64_t t = monotonic_ns();
        count_label_erasures(0, fb.height());
        XPutImage(dpy_, picture(), gc_, image_, 0, 0, 0, 0, static_cast<unsigned>(fb.width()),
                  static_cast<unsigned>(fb.height()));
        // The whole picture was replaced: every cached label goes back on, none is placed again.
        // While a drag holds presentation the packed image is the approved one, so the names that
        // went up with it come back as they were, whatever the toggles say now; release
        // publishes the requested set (#346 with #263).
        if (!presentation_held(model_)) {
            labels_shown_ = labels_wanted();
            if (labels_shown_)
                place_map_labels();
        }
        if (labels_shown_)
            draw_map_labels(0, fb.height(), true);
        show_picture(0, fb.height());
        if (tip_visible_)
            draw_tip(); // the same pixels again, over the repainted window
        XSync(dpy_, False);
        t_.present_ms.push_back(ms_since(t));
        // The oracle compares with the frame last composed, which a held repaint no longer matches.
        if (opt_.verify_pixels && !presentation_held(model_)) {
            pixels_ok_ &= verify_window();
        }
    }

    void upload(int first_row, int end_row) {
        if (!fb_ || image_ == nullptr)
            return;
        Framebuffer& fb = *fb_;
        upload_dirty_ = false;
        std::uint64_t t = monotonic_ns();
        // Overlays and the progress bar go on a copy (or the bar on the frame for this upload), so
        // the rendered frame stays exactly as it was and clearing an overlay needs no re-render.
        const bool settled = frame_settled(model_, runner_.unfinished());
        // Country labels also follow held drags; the full set goes on from the first Refine frame
        // after release, over terrain that may still be refining.
        const bool show_labels = labels_wanted();
        const bool placed =
            show_labels && !keeping_released_names() && !placement_.valid_for(label_key());
        // A new frame means a new view or new labels: the tooltip belongs to the old ones.
        const bool tip_over_rows = tip_visible_;
        // Labels leaving, labels replaced by a new placement, or a tooltip: wipe the whole window.
        // Otherwise only the given rows go up, and only the labels they cover are drawn again.
        const bool whole = (labels_shown_ && (!show_labels || placed)) || tip_over_rows;
        if (whole) {
            first_row = 0;
            end_row = fb.height();
        }
        const bool draw_all = whole || !labels_shown_; // no labels on the window yet
        const double progress = bar_progress(model_, runner_.job());
        if (progress >= 0.0 || bar_shown_) { // a bar to draw, or one to wipe: cover its rows
            first_row = std::min(first_row, fb.height() - kProgressBarRows);
            end_row = fb.height();
        }
        shown_.set_scale_units(model_.prefs.units);
        const Framebuffer* shown = &shown_.begin(overlays_, fb, model_.camera,
                                                 static_cast<std::int64_t>(std::time(nullptr)),
                                                 settled, progress, model_.selection);
        // make_buffers() validated the format and sized the image and the frame together, so this
        // cannot fail for the buffers it built. If it ever does, the image keeps the last approved
        // frame (a failed conversion writes nothing), nothing is put on the window, and the work
        // stays marked as ahead of it. The tooltip, hover and label state still describe the
        // window, so they change only below, once the frame is going up.
        if (!convert_pixels(*shown, format_, reinterpret_cast<std::uint8_t*>(image_->data),
                            static_cast<std::size_t>(image_->bytes_per_line))) {
            shown_.end();
            upload_dirty_ = true;
            if (convert_failures_++ == 0)
                std::fprintf(stderr, "poodle-earth: frame conversion failed; not shown\n");
            return;
        }
        tip_visible_ = false;
        hover_.invalidate();
        count_label_erasures(first_row, end_row); // before a new placement replaces the old one
        if (placed)
            place_map_labels();
        shown_quick_ = shown_.quick();
        bar_shown_ = shown_.bar();
        shown_frame_ = shown;
        t_.pack_ms.push_back(ms_since(t));
        t = monotonic_ns();
        XPutImage(dpy_, picture(), gc_, image_, 0, first_row, 0, first_row,
                  static_cast<unsigned>(fb.width()), static_cast<unsigned>(end_row - first_row));
        labels_shown_ = show_labels;
        if (show_labels)
            draw_map_labels(first_row, end_row, draw_all);
        // Names that were not up yet were drawn in every row, not only in these.
        const bool new_names = show_labels && draw_all;
        show_picture(new_names ? 0 : first_row, new_names ? fb.height() : end_row);
        XSync(dpy_, False);
        t_.present_ms.push_back(ms_since(t));
        if (opt_.verify_pixels) {
            pixels_ok_ &= verify_window();
        }
        shown_.end(); // the frame is as it was rendered
    }

    // --- Hover names (#220): a stationary pointer on a dot whose name is not drawn. ---
    // The tooltip is drawn straight on the window, over the finished picture, so showing or
    // clearing it never renders; clearing puts the packed image back with `resend`.
    bool hover_possible() const {
        return has_focus_ && !button_down_ && label_gc_ && label_font_ && image_ && frame_valid_ &&
               !overlays_.measuring() && frame_settled(model_, runner_.unfinished()) &&
               !presentation_held(model_);
    }
    void update_hover() {
        const std::uint64_t now = monotonic_ns() / 1000000ULL;
        if (button_down_) {
            hover_.dismiss(pointer_); // a click or drag is not a rest; stay quiet until it moves
            hide_tip();
        } else if (!hover_possible()) {
            hover_.invalidate();
            hide_tip();
        } else if (hover_.rest(pointer_, now)) {
            hide_tip();
            if (!overlays_.place_at(model_.camera, pointer_, model_.selection))
                hover_.reset(); // nothing to name here: no wake, no work until the pointer moves
        }
        if (hover_.ready(now)) {
            hover_.take();
            const auto city =
                hover_city(overlays_, model_.camera, hover_.at(),
                           labels_shown_ ? std::span<const std::uint32_t>(drawn_cities_)
                                         : std::span<const std::uint32_t>(),
                           model_.selection);
            if (city)
                show_tip(*city);
            else if (overlays_.place_at(model_.camera, hover_.at(), model_.selection))
                ++tooltips_suppressed_; // its name is already on the map
        }
        if (tip_clear_) {
            tip_clear_ = false;
            if (frame_valid_ && !need_redraw_)
                resend();
        }
    }
    void show_tip(std::uint32_t city) {
        const std::string_view name =
            places_.has_value() ? places_->name(city) : std::string_view{};
        if (name.empty())
            return;
        tip_name_ = name; // views the pack, which outlives the window
        tip_visible_ = true;
        draw_tip();
        XFlush(dpy_);
        ++tooltips_shown_;
        if (tooltip_names_.size() < 256)
            tooltip_names_.emplace_back(name);
    }
    void hide_tip() {
        if (!tip_visible_)
            return;
        tip_visible_ = false;
        tip_clear_ = true;
        ++tooltip_clears_;
    }
    // A small box beside the pointer, below it unless that runs out of the viewport, clamped to it.
    void draw_tip() {
        const std::string_view name = tip_name_;
        constexpr int kPad = 3, kBelow = 20, kAbove = 12, kRight = 12;
        const int view_w = model_.camera.width, view_h = model_.camera.height;
        int length = static_cast<int>(name.size());
        // XDrawString and XTextWidth take an explicit length; the name need not be NUL-terminated.
        // NOLINTBEGIN(bugprone-suspicious-stringview-data-usage)
        while (length > 1 && XTextWidth(label_font_, name.data(), length) + 2 * kPad > view_w)
            --length;
        const int width = XTextWidth(label_font_, name.data(), length) + 2 * kPad;
        const int height = label_font_->ascent + label_font_->descent + 2 * kPad;
        const auto at = hover_.at();
        int x = static_cast<int>(at.x) + kRight;
        int y = static_cast<int>(at.y) + kBelow;
        if (y + height > view_h)
            y = static_cast<int>(at.y) - kAbove - height;
        x = std::max(0, std::min(x, view_w - width));
        y = std::max(0, std::min(y, view_h - height));
        const int screen = DefaultScreen(dpy_);
        XSetForeground(dpy_, label_gc_, WhitePixel(dpy_, screen));
        XFillRectangle(dpy_, win_, label_gc_, x, y, static_cast<unsigned>(width),
                       static_cast<unsigned>(height));
        XSetForeground(dpy_, label_gc_, BlackPixel(dpy_, screen));
        XDrawRectangle(dpy_, win_, label_gc_, x, y, static_cast<unsigned>(width - 1),
                       static_cast<unsigned>(height - 1));
        XDrawString(dpy_, win_, label_gc_, x + kPad, y + kPad + label_font_->ascent, name.data(),
                    length);
        // NOLINTEND(bugprone-suspicious-stringview-data-usage)
    }

    CursorTarget cursor_target() const {
        return {focused_country(model_.selection).has_value(),
                overlays_.clickable_at(model_.camera, pointer_, model_.selection)};
    }
    void update_cursor() {
        const auto intent = cursor_for(model_, pointer_, cursor_target());
        if (intent != cursor_) {
            cursor_ = intent;
            XDefineCursor(dpy_, win_, cursors_[static_cast<unsigned>(intent)]);
            ++cursor_changes_;
        }
    }
    void draw_toolbar() {
        toolbar_cache_ = toolbar_state(model_);
        static constexpr std::array<const char*, kCommandCount> labels = {
            "Left",      "Right",   "Up",       "Down",      "Zoom in", "Zoom out", "Reset",
            "Graticule", "Borders", "North up", "Trackball", "Quit",    "Style"};
        const int screen = DefaultScreen(dpy_);
        const auto white = WhitePixel(dpy_, screen), black = BlackPixel(dpy_, screen);
        XSetForeground(dpy_, gc_, white);
        XFillRectangle(dpy_, toolbar_, gc_, 0, 0, kToolbarWidth, kToolbarHeight + 56);
        for (std::size_t i = 0; i < kCommandCount; ++i) {
            const auto state = toolbar_cache_[i];
            if (!state.visible)
                continue;
            const auto r = toolbar_button(static_cast<Command>(i));
            XSetForeground(dpy_, gc_, state.checked ? black : white);
            XFillRectangle(dpy_, toolbar_, gc_, r.x, r.y, r.width, r.height);
            XSetForeground(dpy_, gc_, black);
            if (state.enabled)
                XDrawRectangle(dpy_, toolbar_, gc_, r.x, r.y, r.width - 1, r.height - 1);
            XSetForeground(dpy_, gc_, state.checked ? white : black);
            XDrawString(dpy_, toolbar_, gc_, r.x + 6, r.y + 18, labels[i],
                        static_cast<int>(std::strlen(labels[i])));
        }
        if (label_gc_) {
            XSetForeground(dpy_, gc_, black);
            XDrawRectangle(dpy_, toolbar_, gc_, 8, kToolbarHeight, 122, 22);
            const char* label = country_names_ ? "[x] Country Names" : "[ ] Country Names";
            XDrawString(dpy_, toolbar_, gc_, 13, kToolbarHeight + 15, label,
                        static_cast<int>(std::strlen(label)));
            XDrawRectangle(dpy_, toolbar_, gc_, 8, kToolbarHeight + 28, 122, 22);
            const char* city_label = city_names_ ? "[x] City Names" : "[ ] City Names";
            XDrawString(dpy_, toolbar_, gc_, 13, kToolbarHeight + 43, city_label,
                        static_cast<int>(std::strlen(city_label)));
        }
    }
    bool handle(XEvent& ev) {
        const std::uint64_t now = monotonic_ns() / 1000000ULL;
        if (info_.handle(ev))
            return false;
        if (const auto r = prefs_pane_.handle(ev); r.handled) {
            if (r.next)
                return apply(SetPreferences{*r.next});
            return false;
        }
        if (const auto r = styles_.handle(ev); r.handled) {
            if (const auto pick = looks_pick(model_.terrain_style, r.picked))
                return apply(CommandIssued{now, *pick});
            return false;
        }
        // Before the globe window's cases: closing Find closes Find, not the program.
        if (find_) {
            if (const auto r = find_->handle(ev); r.handled)
                return r.chosen ? choose_found(*r.chosen, now) : false;
        }
        if (ev.xany.window == toolbar_) {
            if (ev.type == Expose && ev.xexpose.count == 0)
                draw_toolbar();
            if (ev.type == ClientMessage && static_cast<Atom>(ev.xclient.data.l[0]) == wm_delete_)
                XUnmapWindow(dpy_, toolbar_);
            if (ev.type == KeyPress)
                return on_key(XLookupKeysym(&ev.xkey, 0), now);
            if (ev.type == ButtonPress && ev.xbutton.button == Button1) {
                if (label_gc_ && ev.xbutton.x >= 8 && ev.xbutton.x <= 130 &&
                    ev.xbutton.y >= kToolbarHeight && ev.xbutton.y <= kToolbarHeight + 22) {
                    country_names_ = !country_names_;
                    reshow();
                    draw_toolbar();
                    return false;
                }
                if (label_gc_ && ev.xbutton.x >= 8 && ev.xbutton.x <= 130 &&
                    ev.xbutton.y >= kToolbarHeight + 28 && ev.xbutton.y <= kToolbarHeight + 50) {
                    city_names_ = !city_names_;
                    reshow();
                    draw_toolbar();
                    return false;
                }
                const auto hit = toolbar_hit({double(ev.xbutton.x), double(ev.xbutton.y)});
                if (hit) {
                    const auto state = toolbar_state(model_)[static_cast<std::size_t>(*hit)];
                    if (state.visible && state.enabled) {
                        ++toolbar_commands_;
                        return apply(CommandIssued{now, *hit});
                    }
                }
            }
            return false;
        }
        if (ev.type == ButtonPress || ev.type == ButtonRelease) {
            pointer_ = {double(ev.xmotion.x), double(ev.xmotion.y)};
            update_cursor();
        }
        if (ev.type == ButtonPress || ev.type == ButtonRelease) {
            if (ev.xbutton.button == Button1)
                button_down_ = ev.type == ButtonPress;
            hover_.dismiss(pointer_);
            hide_tip();
        }
        switch (ev.type) {
        case FocusIn:
        case FocusOut:
            if (ev.xfocus.mode != NotifyGrab && ev.xfocus.mode != NotifyUngrab) {
                has_focus_ = ev.type == FocusIn;
                if (!has_focus_) {
                    hover_.invalidate();
                    hide_tip();
                }
            }
            return false;
        case EnterNotify:
            pointer_ = {double(ev.xcrossing.x), double(ev.xcrossing.y)};
            update_cursor();
            return false;
        case LeaveNotify:
            hover_.reset();
            pointer_ = {-1e20, -1e20};
            update_cursor();
            return false;
        case Expose:
            if (ev.xexpose.count == 0) {
                first_expose_ = true;
                return apply(Repaint{});
            }
            return false;
        case ConfigureNotify: {
            const int w = ev.xconfigure.width - StyleWindow::kWidth;
            const int h = ev.xconfigure.height;
            if ((w != model_.camera.width || h != model_.camera.height) && make_buffers(w, h))
                return apply(Resize{w, h});
            // The WM already changed the native window. On refusal keep the old viewport at
            // (0,0), clipped by the window, with newly exposed space in its black background.
            // Expose uploads the retained frame; do not change the model or retry in a loop.
            return false;
        }
        case ButtonPress:
            if (ev.xbutton.button == Button1) {
                return apply(PointerDown{now, static_cast<double>(ev.xbutton.x),
                                         static_cast<double>(ev.xbutton.y)});
            }
            if (ev.xbutton.button == Button4) {
                return apply(Wheel{now, 1});
            }
            if (ev.xbutton.button == Button5) {
                return apply(Wheel{now, -1});
            }
            return false;
        case ButtonRelease:
            if (ev.xbutton.button == Button1)
                return apply(PointerUp{now});
            return false;
        case MotionNotify: {
            // Only the latest position of a run of motion matters. Stop at any other event: taking
            // a motion from behind a queued press or release would lose the drag, or its end.
            while (XEventsQueued(dpy_, QueuedAfterReading) > 0) {
                XEvent next;
                XPeekEvent(dpy_, &next);
                if (next.type != MotionNotify || next.xmotion.window != win_)
                    break;
                XNextEvent(dpy_, &ev);
            }
            pointer_ = {double(ev.xmotion.x), double(ev.xmotion.y)};
            update_cursor();
            if ((ev.xmotion.state & Button1Mask) != 0) {
                return apply(PointerMove{now, static_cast<double>(ev.xmotion.x),
                                         static_cast<double>(ev.xmotion.y)});
            }
            return false;
        }
        case SelectionRequest:
            answer_selection(ev.xselectionrequest);
            return false;
        case SelectionClear:
            return false;
        case KeyPress: {
            hover_.dismiss(pointer_); // a key is an answer to the tooltip, whatever it does
            hide_tip();
            const KeySym sym = XLookupKeysym(&ev.xkey, 0);
            if ((ev.xkey.state & ControlMask) && (sym == XK_c || sym == XK_C)) {
                copy_card();
                return false;
            }
            return on_key(sym, now);
        }
        case ClientMessage:
            return static_cast<Atom>(ev.xclient.data.l[0]) == wm_delete_;
        default:
            return false;
        }
    }

    // Copy Information: take the CLIPBOARD and PRIMARY selections; the text is the card as it is
    // when someone asks (it is copied here too, so a later pick does not change what was copied).
    void copy_card() {
        char text[1024];
        copied_ = std::string(text, card_text(info_.card(), text, sizeof text, '\n'));
        XSetSelectionOwner(dpy_, XInternAtom(dpy_, "CLIPBOARD", False), win_, CurrentTime);
        XSetSelectionOwner(dpy_, XA_PRIMARY, win_, CurrentTime);
    }
    void answer_selection(const XSelectionRequestEvent& request) {
        XSelectionEvent reply{};
        reply.type = SelectionNotify;
        reply.display = request.display;
        reply.requestor = request.requestor;
        reply.selection = request.selection;
        reply.target = request.target;
        reply.time = request.time;
        reply.property = None;
        const Atom property = request.property != None ? request.property : request.target;
        const Atom utf8 = XInternAtom(dpy_, "UTF8_STRING", False);
        const Atom targets = XInternAtom(dpy_, "TARGETS", False);
        if (request.target == targets) {
            const Atom list[] = {targets, XA_STRING, utf8};
            XChangeProperty(dpy_, request.requestor, property, XA_ATOM, 32, PropModeReplace,
                            reinterpret_cast<const unsigned char*>(list), 3);
            reply.property = property;
        } else if (request.target == XA_STRING || request.target == utf8) {
            // ASCII only until #84 settles the text encoding, so both targets are the same bytes.
            XChangeProperty(dpy_, request.requestor, property, request.target, 8, PropModeReplace,
                            reinterpret_cast<const unsigned char*>(copied_.data()),
                            static_cast<int>(copied_.size()));
            reply.property = property;
        }
        XSendEvent(dpy_, request.requestor, False, NoEventMask, reinterpret_cast<XEvent*>(&reply));
    }

    bool on_key(KeySym sym, std::uint64_t now) {
        // Arrow, Page and function keys are decoded here; typed characters go through the shared
        // table so both front ends bind the same shortcuts.
        std::optional<Command> command;
        int ch = 0;
        switch (sym) {
        case XK_F2:
            XMapRaised(dpy_, toolbar_);
            return false;
        case XK_Left:
            command = Command::Left;
            break;
        case XK_Right:
            command = Command::Right;
            break;
        case XK_Up:
            command = Command::Up;
            break;
        case XK_Down:
            command = Command::Down;
            break;
        case XK_Prior: // Page Up: wheel drivers send it
            command = Command::ZoomIn;
            break;
        case XK_Next:
            command = Command::ZoomOut;
            break;
        case XK_KP_Add:
            ch = '+';
            break;
        case XK_KP_Subtract:
            ch = '-';
            break;
        case XK_Escape:
            ch = 27;
            break;
        default:
            ch = sym < 0x80 ? static_cast<int>(sym) : 0;
            break;
        }
        if (!command && (ch == 'f' || ch == '/')) { // Find (#393)
            open_find();
            return false;
        }
        const auto binding = binding_for_char(ch);
        if (!command)
            command = binding.command;
        // Escape hides Help before it can quit.
        if (help_shown_ && ch == 27) {
            toggle_help(false);
            return false;
        }
        if (command)
            return apply(CommandIssued{now, *command});
        switch (binding.overlay) {
        case KeyBinding::Overlay::Night:
            overlays_.toggle_night();
            reshow();
            break;
        case KeyBinding::Overlay::Measure:
            overlays_.toggle_measure();
            if (help_shown_ && measure_replaces_help(binding.overlay, overlays_.measuring()))
                toggle_help(false);
            reshow();
            break;
        case KeyBinding::Overlay::Help:
            toggle_help(!help_shown_);
            break;
        case KeyBinding::Overlay::Nothing:
            break;
        }
        return false;
    }
    // The controls list takes the information pane as a card; hiding it, or any new card, puts the
    // blank card back.
    void toggle_help(bool show) {
        help_shown_ = show;
        info_.show(show ? help_card(Frontend::X11) : nothing_selected_card());
    }

    Display* dpy_;
    const Scene& scene_;
    ElevationPacks& packs_;
    Options opt_;
    Model model_;
    RoleFonts fonts_; // the sans fonts for every role; owns label_font_ and the other label fonts
    LabelInk label_ink_;
    InfoWindow info_;
    CardLines find_card_lines_{}; // lines of the Find result card shown in info_ (#137, #393)
    StyleWindow styles_;
    PrefsPane prefs_pane_;
    std::string copied_; // the text offered for the selections
    Preferences shown_prefs_{};
    static constexpr int kInfoTop = StyleWindow::kHeight + PrefsPane::kHeight;
    std::optional<Places> places_;
    std::optional<PlaceScene> place_scene_;
    std::optional<Countries> countries_;
    std::optional<FindPlacesWindow> find_; // after the catalogs it points at
    std::size_t finds_chosen_ = 0;
    std::optional<CountryScene> country_scene_;
    std::vector<LabelCandidate> country_labels_;
    std::string capitals_; // the text of country_labels_ when names are in capitals
    bool country_names_ = true;
    bool city_names_ = true;
    std::vector<LabelCandidate> place_labels_;
    NameBuffers name_buffers_{0};
    std::vector<PlacedLabel> placed_labels_ = std::vector<PlacedLabel>(kMaxMapNames);
    // The country names of the previous drag frame, placed first in the next one (#346).
    std::array<std::size_t, kMaxPlacedLabels> kept_countries_{};
    ReleasedDragNames released_names_;
    // Cadence experiment (#346): the camera the placed labels sit under, whether they were chosen
    // during a held drag, and drag frames since that choice.
    Camera label_camera_{};
    bool placement_in_drag_ = false;
    std::size_t drag_frames_since_selection_ = 0;
    std::size_t drag_label_reattaches_ = 0;
    double drag_label_reattach_ms_ = 0.0;
    XFontStruct* label_bold_font_ = nullptr;
    GC label_bold_gc_ = nullptr;
    XFontStruct* label_small_font_ = nullptr;
    GC label_small_gc_ = nullptr;
    Overlays overlays_;
    std::size_t info_cards_ = 0;
    Window win_ = 0, toolbar_ = 0;
    std::array<Cursor, 4> cursors_{};
    CursorIntent cursor_ = CursorIntent::Arrow;
    ScreenPoint pointer_{-1e20, -1e20};
    ToolbarState toolbar_cache_{};
    std::size_t toolbar_commands_ = 0, cursor_changes_ = 0;
    GC gc_ = nullptr, label_gc_ = nullptr;
    XFontStruct* label_font_ = nullptr;
    std::string_view label_family_; // the family chosen for the map labels; empty if none loaded
    bool labels_shown_ = false;     // the cached labels are on the window
    // The labels placed for the current view (#256): counts into placed_labels_ and their key.
    LabelPlacement placement_;
    std::uint32_t label_fonts_rev_ = 0;
    std::size_t label_requests_ = 0; // X requests made for label text, for --stats
    // Label work, for --stats: placements, labels drawn, labels a pixel copy covered while on the
    // window, copies that covered at least one, and release-to-names time of the last drag.
    std::size_t label_placements_ = 0, labels_drawn_ = 0, labels_erased_ = 0;
    std::size_t label_erase_passes_ = 0;
    std::size_t drag_label_placements_ = 0, drag_label_draws_ = 0;
    double drag_label_placement_ms_ = 0.0, drag_label_draw_ms_ = 0.0;
    std::uint64_t release_ns_ = 0;
    bool names_after_release_ = false;
    double release_to_names_ms_ = -1.0;
    // Hover names. `drawn_cities_` are the pack records whose names the cached placement holds;
    // they are on the window while labels_shown_.
    HoverDwell hover_;
    std::vector<std::uint32_t> drawn_cities_;
    bool has_focus_ = true, button_down_ = false;
    bool tip_visible_ = false, tip_clear_ = false;
    std::string_view tip_name_;
    std::size_t tooltips_shown_ = 0, tooltips_suppressed_ = 0, tooltip_clears_ = 0;
    std::vector<std::string> tooltip_names_;
    Visual* visual_ = nullptr;
    int depth_ = 0;
    Atom wm_delete_ = 0;
    XImage* image_ = nullptr;
    Pixmap canvas_ = 0; // the globe with its names, off screen; 0 if the server refused it (#457)
    PixelFormat format_{};
    std::optional<Framebuffer> fb_;
    std::size_t wake_ticks_ = 0;
    std::uint64_t wake_at_ms_ = 0;
    std::optional<MovingGlobe> moving_globe_; // --moving-globe
    RefineRunner runner_{scene_}; // the refinement job, the zoom preview and the markers
    ShownFrame shown_; // overlays and the bar, built on a copy of the frame for each upload
    const Framebuffer* shown_frame_ = nullptr; // what the window last got (fb_ or an overlay copy)
    bool bar_shown_ = false;                   // the last upload drew the progress bar
    unsigned zoom_previews_ = 0;
    double max_turn_ms_ = 0;
    double max_refine_turn_ms_ = 0;
    unsigned refinement_jobs_ = 0;
    unsigned terrain_refusals_ = 0; // refinements refused for a pack of the wrong size (#266)
    unsigned convert_failures_ = 0; // upload() conversions refused (unreachable; see upload)
    std::size_t refine_bands_ = 0;
    std::uint64_t next_upload_ms_ = 0;
    bool upload_dirty_ = false;
    bool shown_quick_ = false; // the frame on screen has the cheap overlays; show the full ones
    double refine_work_ms_ = 0;
    bool pixels_ok_ = true;
    std::size_t verified_frames_ = 0;
    std::size_t verify_skipped_ = 0; // frames not read back because the window was smaller (#358)
    bool need_redraw_ = true;
    bool first_expose_ = false;
    bool help_shown_ = false;
    bool frame_valid_ = false; // fb_ and image_ hold a rendered frame
    bool script_active_ = false;
    bool script_started_ = false;
    std::vector<Msg> script_;
    Timings t_;
    double idle_cpu_ms_ = 0.0;
    std::size_t idle_frames_ = 0;
};

} // namespace

int main(int argc, char** argv) {
    if (argc == 2 && (std::string_view(argv[1]) == "--help" || std::string_view(argv[1]) == "-h")) {
        std::puts(R"(Usage: poodle-earth [options]
An offline globe for X11.

Options:
  -h, --help          Show this help and exit.
  --version           Show the version, build commit and date, then exit.
  --size WxH          Set the initial globe size in pixels.
  --atlas FILE        Load a local atlas in place of the built-in atlas.
  --elevation FILE    Load a local elevation pack. Repeat up to three times.

Diagnostics:
  --script TRACE       Replay a recorded interaction trace.
  --strict-script      Fail on a malformed trace line instead of skipping it.
  --exit-when-done     Exit when trace replay is complete.
  --idle-seconds N     Measure idle time for N seconds after replay (0-3600).
  --verify-pixels      Check displayed pixels against the rendered frame.
  --stats              Print JSON timing and frame statistics.
  --no-zoom-preview    Disable the quick zoom preview.
  --no-names           Start with country and city names off.
  --drag-label-cadence N  Choose drag-frame country names every N frames (default 4;
                       1 = every frame); between, the chosen names follow the globe.
  --label-style STYLE  Experiment: shadow (default), halo4, halo8 or light.
  --label-masks        Experiment: draw names from masks kept by the X server.
  --label-mark-picked  Experiment: swap the colours of the picked name.
  --country-capitals   Experiment: country names in capitals.
  --moving-globe W:S   Experiment: color the globe while it moves, from a texture W texels
                       wide (36, 90, 180 or 360), sampled every S pixels (1..8).
  --finish-refinement  Finish each refinement before the next trace message.)");
        return 0;
    }
    if (argc == 2 && std::string_view(argv[1]) == "--version") {
        const auto revision =
            kBuildRevision.empty() ? std::string_view("unavailable") : kBuildRevision;
        std::printf("poodle-earth %.*s (build %.*s", static_cast<int>(kVersion.size()),
                    kVersion.data(), static_cast<int>(revision.size()), revision.data());
        if (!kBuildCommitDate.empty()) {
            std::printf(", %.*s UTC", static_cast<int>(kBuildCommitDate.size()),
                        kBuildCommitDate.data());
        }
        std::puts(")");
        return 0;
    }
    Options opt;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--atlas" && i + 1 < argc) {
            opt.atlas_path = argv[++i];
        } else if (a == "--size" && i + 1 < argc) {
            if (!parse_size_arg(argv[++i], kMaxViewportDimension, opt.width, opt.height)) {
                std::fprintf(stderr, "bad --size\n");
                return 2;
            }
        } else if (a == "--elevation" && i + 1 < argc) {
            if (opt.elevation_count == opt.elevation_paths.size()) {
                std::fprintf(stderr, "too many elevation packs\n");
                return 2;
            }
            opt.elevation_paths[opt.elevation_count++] = argv[++i];
        } else if (a == "--script" && i + 1 < argc) {
            opt.script_path = argv[++i];
        } else if (a == "--strict-script") {
            opt.strict_script = true;
        } else if (a == "--exit-when-done") {
            opt.exit_when_done = true;
        } else if (a == "--finish-refinement") {
            opt.finish_refinement = true;
        } else if (a == "--no-zoom-preview") {
            opt.no_zoom_preview = true;
        } else if (a == "--no-names") {
            opt.no_names = true;
        } else if (a == "--idle-seconds" && i + 1 < argc) {
            if (!parse_int_arg(argv[++i], 0, 3600, opt.idle_seconds)) {
                std::fprintf(stderr, "bad --idle-seconds (0..3600)\n");
                return 2;
            }
        } else if (a == "--verify-pixels") {
            opt.verify_pixels = true;
        } else if (a == "--stats") {
            opt.stats = true;
        } else if (a == "--label-style" && i + 1 < argc) {
            const auto style = parse_label_style(argv[++i]);
            if (!style) {
                std::fprintf(stderr, "bad --label-style (shadow, halo4, halo8 or light)\n");
                return 2;
            }
            opt.label_style = *style;
        } else if (a == "--label-masks") {
            opt.label_masks = true;
        } else if (a == "--label-mark-picked") {
            opt.label_mark_picked = true;
        } else if (a == "--country-capitals") {
            opt.country_capitals = true;
        } else if (a == "--drag-label-cadence" && i + 1 < argc) {
            if (!parse_int_arg(argv[++i], 1, 60, opt.drag_label_cadence)) {
                std::fprintf(stderr, "bad --drag-label-cadence (1..60)\n");
                return 2;
            }
        } else if (a == "--moving-globe" && i + 1 < argc) {
            const std::string value = argv[++i];
            const auto colon = value.find(':');
            if (colon == std::string::npos ||
                !parse_int_arg(value.substr(0, colon).c_str(), 36, 360, opt.moving_width) ||
                !parse_int_arg(value.substr(colon + 1).c_str(), 1, kMaxMovingStep,
                               opt.moving_step) ||
                (opt.moving_width != 36 && opt.moving_width != 90 && opt.moving_width != 180 &&
                 opt.moving_width != 360)) {
                std::fprintf(stderr, "bad --moving-globe (36, 90, 180 or 360, then :1 to :8)\n");
                return 2;
            }
        } else {
            std::fprintf(stderr,
                         "poodle-earth: unknown or incomplete option '%s'\n"
                         "Try 'poodle-earth --help' for usage.\n",
                         argv[i]);
            return 2;
        }
    }
    if (opt.width < 1 || opt.height < 1 || opt.width > kMaxViewportDimension ||
        opt.height > kMaxViewportDimension || opt.idle_seconds < 0 || opt.idle_seconds > 3600) {
        std::fprintf(stderr, "bad arguments\n");
        return 2;
    }

    std::vector<std::uint8_t> atlas_file;
    const std::uint8_t* atlas_data = kEmbeddedAtlasData;
    std::size_t atlas_size = kEmbeddedAtlasSize;
    if (opt.atlas_path != nullptr) {
        if (!read_file(opt.atlas_path, atlas_file)) {
            std::fprintf(stderr, "poodle-earth: cannot read %s\n", opt.atlas_path);
            return 2;
        }
        atlas_data = atlas_file.data();
        atlas_size = atlas_file.size();
    }
    AtlasError err = AtlasError::Ok;
    const auto atlas = Atlas::parse(atlas_data, atlas_size, &err);
    if (!atlas) {
        std::fprintf(stderr, "poodle-earth: atlas: %s\n", atlas_error_name(err));
        return 2;
    }

    const auto scene = Scene::create(*atlas);
    if (!scene) {
        std::fprintf(stderr, "poodle-earth: out of memory building the scene\n");
        return 2;
    }

    ElevationPacks packs;
    if (!packs.initialize(kEmbeddedElevationData, kEmbeddedElevationSize))
        std::fprintf(stderr, "poodle-earth: %s; showing outlines\n", packs.error());
    // Like Classic, the built-in terrain is the one-degree level alone, so a default settle
    // refines once (#368). Finer terrain is an explicit --elevation import.
    for (unsigned i = 0; i < opt.elevation_count; ++i)
        if (!packs.import_file(opt.elevation_paths[i])) {
            std::fprintf(stderr, "poodle-earth: %s\n", packs.error());
            return 2;
        }
    Display* dpy = XOpenDisplay(nullptr);
    if (dpy == nullptr) {
        std::fprintf(stderr,
                     "poodle-earth: cannot open display (is DISPLAY set and authorized?)\n");
        return 1;
    }
    int rc = 0;
    {
        App app(dpy, *scene, packs, opt);
        app.set_script(opt.script_path != nullptr);
        if (!app.init()) {
            rc = 1;
        } else {
            rc = app.run();
            if (opt.stats) {
                app.print_stats();
            }
        }
    }
    XCloseDisplay(dpy);
    return rc;
}
