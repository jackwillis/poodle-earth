// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// Classic PowerPC proof of life: Toolbox window, RGB555 GWorld and wake-driven input loop.
#include "about_window.hpp"
#include "classic_present.hpp"
#include "classic_wait.hpp"
#include "classic_window_fit.hpp"
#include "clock.hpp"
#include "find_window.hpp"
#include "globe/app.hpp"
#include "globe/card_text.hpp"
#include "globe/controls.hpp"
#include "globe/embedded_atlas.hpp"
#include "globe/embedded_countries.hpp"
#include "globe/embedded_elevation.hpp"
#include "globe/embedded_landclasses.hpp"
#include "globe/embedded_places.hpp"
#include "globe/label_cache.hpp"
#include "globe/looks.hpp"
#include "globe/map_names.hpp"
#include "globe/menus.hpp"
#include "globe/overlays.hpp"
#include "globe/refine_runner.hpp"
#include "globe/shown_frame.hpp"
#include "globe/strings.hpp"
#include "globe/terrain.hpp"
#include "globe/zoom.hpp"
#include "menu_bar.hpp"
#include "pascal_title.hpp"
#include "pixel_format.hpp"
#include "prefs_window.hpp"
#include "retained_frame.hpp"
#include "scale_label.hpp"
#include "settle_timer.hpp"
#include "sidebar.hpp"
#include "wall_clock.hpp"
#ifdef GLOBE_TIMING_TITLE
#include "build_revision.hpp"
#include "globe/crc32.hpp"
#include "globe/version.hpp"
#include "timing_log.hpp"
#include "timing_log_file.hpp"
#include "timing_title.hpp"
#include "trace_replay_file.hpp"
#include "window_reader.hpp"
#include <Gestalt.h>
#endif
#include <Dialogs.h>
#include <Events.h>
#include <Memory.h>
#include <Menus.h>
#include <OSUtils.h>
#include <Quickdraw.h>
#include <TextEdit.h>
#include <Windows.h>
#include <algorithm>
#include <array>
#include <cstring>
#include <optional>
#include <string_view>
#include <vector>
using namespace globe;
static_assert(next_terrain_style(TerrainStyle::Map) == TerrainStyle::Relief);
static_assert(next_terrain_style(TerrainStyle::Relief) == TerrainStyle::Map);
namespace {
// Prefer short foreground turns to maximum settle throughput. Copy time counts in the slice.
constexpr std::uint64_t kWorkSliceMs = 16;
// Held drags choose country names every this many frames (#346; owner decision 2026-12-23: 4).
// Between, the chosen names follow the globe. Override with cmake -DGLOBE_DRAG_LABEL_CADENCE=N;
// 1 = every frame.
#ifndef GLOBE_DRAG_LABEL_CADENCE
#define GLOBE_DRAG_LABEL_CADENCE 4
#endif
constexpr unsigned kDragLabelCadence = GLOBE_DRAG_LABEL_CADENCE;
// Experiment (#346): keep city dots and city names on the globe during a held drag. Off unless
// built with cmake -DGLOBE_DRAG_CITIES=1.
#ifndef GLOBE_DRAG_CITIES
#define GLOBE_DRAG_CITIES 0
#endif
constexpr bool kDragCities = GLOBE_DRAG_CITIES != 0;
// Experiment (#38): countries and cities name themselves by turns. Off unless built with cmake
// -DGLOBE_NAME_TURNS=1,1,0: countries a turn, cities a turn, whether the leading countries take
// turns too.
#ifndef GLOBE_NAME_TURNS
#define GLOBE_NAME_TURNS 0, 0, 0
#endif
constexpr NameTurns kNameTurns{GLOBE_NAME_TURNS};
#define GLOBE_TEXT_OF(...) #__VA_ARGS__
#define GLOBE_TEXT(...) GLOBE_TEXT_OF(__VA_ARGS__)
constexpr unsigned kWorkUnitsPerStep = 64;
// Aim each slice of a frame copied to the window at about this long, so a frame wipes in as fast as
// the machine allows without holding up input (the work slice above is 16 ms).
constexpr std::uint64_t kPresentSliceMs = 6;
// Inside Macintosh, Event Manager: high byte 1 is suspend/resume; low bit 1 is resume.
// The installed Multiversal Events.h omits these two constants.
constexpr unsigned kSuspendResumeMessage = 1;
constexpr unsigned kResumeFlag = 1;
// 'ALRT' id in os9/globe.r: shown when the application cannot start.
constexpr short kStartupAlert = 128;
constexpr short kResizeMemoryAlert = 129;
// The Mac OS 8.1 loader cannot resolve SetThemeCursor from AppearanceLib; a failed
// function call fallback is too late, because required imports resolve before main().
// Classic QuickDraw cursors keep the same intent policy without version-specific APIs.
// 16x16 monochrome QuickDraw cursor: data (black outline), mask (opaque palm), hotspot.
// Uses only InterfaceLib cursor routines, available before Appearance Manager theme cursors.
// Preserve the explicitly authored 16-bit bitmap rows and hotspots.
// clang-format off
Cursor kOpenHandCursor = {
    {
        static_cast<short>(0x0000), static_cast<short>(0x1B6C), static_cast<short>(0x1248), static_cast<short>(0x1248),
        static_cast<short>(0x1248), static_cast<short>(0x16DA), static_cast<short>(0x1002), static_cast<short>(0x1002),
        static_cast<short>(0x7002), static_cast<short>(0x8002), static_cast<short>(0x8002), static_cast<short>(0x4002),
        static_cast<short>(0x2004), static_cast<short>(0x1008), static_cast<short>(0x0FF0), static_cast<short>(0x0000)
    },
    {
        static_cast<short>(0x0000), static_cast<short>(0x1B6C), static_cast<short>(0x1B6C), static_cast<short>(0x1B6C),
        static_cast<short>(0x1B6C), static_cast<short>(0x1FFE), static_cast<short>(0x1FFE), static_cast<short>(0x1FFE),
        static_cast<short>(0x7FFE), static_cast<short>(0xFFFE), static_cast<short>(0xFFFE), static_cast<short>(0x7FFE),
        static_cast<short>(0x3FFC), static_cast<short>(0x1FF8), static_cast<short>(0x0FF0), static_cast<short>(0x0000)
    },
    {7, 7}
};

// 16x16 monochrome QuickDraw cursor: data (black outline), mask (opaque palm), hotspot.
// Uses only InterfaceLib cursor routines, available before Appearance Manager theme cursors.
Cursor kClosedHandCursor = {
    {
        static_cast<short>(0x0000), static_cast<short>(0x0000), static_cast<short>(0x1FF0), static_cast<short>(0x2008),
        static_cast<short>(0x2008), static_cast<short>(0x2008), static_cast<short>(0x4004), static_cast<short>(0x4004),
        static_cast<short>(0x4004), static_cast<short>(0x4004), static_cast<short>(0x2008), static_cast<short>(0x2008),
        static_cast<short>(0x1010), static_cast<short>(0x0FE0), static_cast<short>(0x0000), static_cast<short>(0x0000)
    },
    {
        static_cast<short>(0x0000), static_cast<short>(0x0000), static_cast<short>(0x1FF0), static_cast<short>(0x3FF8),
        static_cast<short>(0x3FF8), static_cast<short>(0x3FF8), static_cast<short>(0x7FFC), static_cast<short>(0x7FFC),
        static_cast<short>(0x7FFC), static_cast<short>(0x7FFC), static_cast<short>(0x3FF8), static_cast<short>(0x3FF8),
        static_cast<short>(0x1FF0), static_cast<short>(0x0FE0), static_cast<short>(0x0000), static_cast<short>(0x0000)
    },
    {7, 7}
};

// 16x16 monochrome QuickDraw cursor: data (black outline), mask (opaque palm), hotspot.
// Uses only InterfaceLib cursor routines, available before Appearance Manager theme cursors.
Cursor kPointingHandCursor = {
    {
        static_cast<short>(0x0300), static_cast<short>(0x0280), static_cast<short>(0x0280), static_cast<short>(0x0280),
        static_cast<short>(0x0280), static_cast<short>(0x02E0), static_cast<short>(0x023C), static_cast<short>(0x0202),
        static_cast<short>(0x3A02), static_cast<short>(0x4602), static_cast<short>(0x4002), static_cast<short>(0x2002),
        static_cast<short>(0x1004), static_cast<short>(0x0808), static_cast<short>(0x07F0), static_cast<short>(0x0000)
    },
    {
        static_cast<short>(0x0300), static_cast<short>(0x0380), static_cast<short>(0x0380), static_cast<short>(0x0380),
        static_cast<short>(0x0380), static_cast<short>(0x03E0), static_cast<short>(0x03FC), static_cast<short>(0x03FE),
        static_cast<short>(0x3BFE), static_cast<short>(0x7FFE), static_cast<short>(0x7FFE), static_cast<short>(0x3FFE),
        static_cast<short>(0x1FFC), static_cast<short>(0x0FF8), static_cast<short>(0x07F0), static_cast<short>(0x0000)
    },
    {0, 6}
};

// clang-format on
void set_classic_cursor(CursorIntent intent) {
    if (intent == CursorIntent::OpenHand)
        SetCursor(&kOpenHandCursor);
    else if (intent == CursorIntent::ClosedHand)
        SetCursor(&kClosedHandCursor);
    else if (intent == CursorIntent::PointingHand)
        SetCursor(&kPointingHandCursor);
    else
        InitCursor();
}
std::uint64_t now_ms() {
    return monotonic_ns() / 1000000;
}
// The Globe window's content rectangle in global coordinates: the screen below the menu bar and
// title bar, less a margin. The sidebar takes its right `Sidebar::kWidth` columns and the globe the
// rest; both stay inside the sizes the grow box allows.
Rect window_content() {
    constexpr short kGap = 6, kTitleBar = 20;
    const Rect screen = (*GetMainDevice())->gdRect; // the menu bar's screen
    const short top = static_cast<short>(screen.top + GetMBarHeight() + kTitleBar + kGap);
    const short left = static_cast<short>(screen.left + kGap);
    const short width = std::clamp<short>(static_cast<short>(screen.right - screen.left - 2 * kGap),
                                          Sidebar::kWidth + kClassicMinGlobeWidth, 1600);
    const short height =
        std::clamp<short>(static_cast<short>(screen.bottom - kGap - top), kClassicMinHeight, 1200);
    return Rect{top, left, static_cast<short>(top + height), static_cast<short>(left + width)};
}
// Keep integer sizing testable without Toolbox; every actual allocation remains fallible.
void fit_to_memory(Rect& r) {
    // The heap zone starts small and grows on demand; until it spans the partition FreeMem sees
    // only a few KB (5,344 bytes at startup on the G4, which shrank the window to its minimum).
    MaxApplZone();
    const auto size =
        fit_classic_window_to_heap(r.right - r.left, r.bottom - r.top, Sidebar::kWidth, FreeMem());
    r.right = static_cast<short>(r.left + size.width);
    r.bottom = static_cast<short>(r.top + size.height);
}
class Application {
  public:
    ~Application() {
        if (world_)
            DisposeGWorld(world_);
        if (mouse_region_)
            DisposeRgn(mouse_region_);
        if (window_)
            DisposeWindow(window_);
    }
    bool init() {
        auto atlas = Atlas::parse(kEmbeddedAtlasData, kEmbeddedAtlasSize);
        if (!atlas)
            return false;
        scene_ = Scene::create(*atlas);
        if (!scene_)
            return false;
        auto elevation = Elevation::parse(kEmbeddedElevationData, kEmbeddedElevationSize);
        if (!elevation)
            return false;
        classes_ = LandClasses::decode(kEmbeddedLandclassesData, kEmbeddedLandclassesSize);
        if (!classes_)
            return false;
        terrain_ = TerrainScene::create(*elevation, &*classes_);
        if (!terrain_)
            return false;
        // The model chooses refinement levels only from grids registered with it (#266), as the
        // X11 front end registers its packs; the runner refuses any other terrain.
        update(model_, RegisterElevation{0, terrain_->grid().width(), terrain_->grid().height()});
        // Picking data are optional: without them clicks do nothing and the overlays still work.
        countries_ = Countries::parse(kEmbeddedCountriesData, kEmbeddedCountriesSize);
        if (countries_) {
            country_scene_ = CountryScene::create(*countries_);
            country_labels_ = countries_->label_candidates();
            longest_forms_.resize(country_labels_.size());
        }
        places_ = Places::parse(kEmbeddedPlacesData, kEmbeddedPlacesSize);
        find_.emplace(countries_ ? &*countries_ : nullptr, places_ ? &*places_ : nullptr);
        if (places_) {
            place_scene_ = PlaceScene::create(*places_);
            place_labels_ = places_->label_candidates();
        }
        name_buffers_ = NameBuffers(places_ ? places_->count() : 0); // so a frame never allocates
        overlays_.attach(countries_ ? &*countries_ : nullptr,
                         country_scene_ ? &*country_scene_ : nullptr, places_ ? &*places_ : nullptr,
                         place_scene_ ? &*place_scene_ : nullptr);
        runner_.set_scene(*scene_);
        runner_.set_places(place_scene_ ? &*place_scene_ : nullptr);
        runner_.set_drag_places(kDragCities);
        Rect bounds = window_content();
        fit_to_memory(bounds);
        const unsigned char title[] = {12,  'P', 'o', 'o', 'd', 'l', 'e',
                                       ' ', 'E', 'a', 'r', 't', 'h'};
        window_ = NewCWindow(nullptr, &bounds, title, true, documentProc,
                             reinterpret_cast<WindowPtr>(-1), true, 0);
        mouse_region_ = NewRgn();
        if (!window_ || !mouse_region_)
            return false;
        SetPortWindowPort(window_);
        const int width = bounds.right - bounds.left, height = bounds.bottom - bounds.top;
        const int globe_width = width - Sidebar::kWidth;
        if (!sidebar_.attach(window_) || !buffers(globe_width, height))
            return false;
        sidebar_.layout(static_cast<short>(width), static_cast<short>(height));
        sidebar_.sync(model_.terrain_style);
        sidebar_.show(nothing_selected_card());
#ifdef GLOBE_TIMING_TITLE
        // Before the first message can start a refinement, so its file write is in no settle.
        log_launch(globe_width, height);
        load_replay();
#endif
        if (globe_width != model_.camera.width || height != model_.camera.height)
            apply(Resize{globe_width, height});
        apply(Tick{now_ms()});
        return true;
    }
    void run() {
        bool quit = false;
        auto turn_start = now_ms();
        while (!quit) {
            const auto before = now_ms();
            if (foreground_ && wake_ && before >= wake_) {
                wake_ = 0;
                apply(Tick{before});
            }
#ifdef GLOBE_TIMING_TITLE
            if (replay_turn())
                break; // the replay is over: leave as Quit does, so the log gets its quit record
#endif
            if (foreground_ && redraw_) {
                const auto frame_t0 = monotonic_ns();
                runner_.render_moving(*fb_, model_, &*terrain_);
                copy(0, fb_->height());
                redraw_ = false;
                if (presentation_held(model_)) {
                    // Held-drag frame: render, convert, names into the GWorld, CopyBits.
                    const auto us = (monotonic_ns() - frame_t0) / 1000;
                    ++drag_frames_;
                    drag_frame_total_us_ += us;
                    drag_frame_max_us_ = std::max(drag_frame_max_us_, us);
                }
            }
            // Give presentation a bounded share before geometry can consume the whole turn.
            if (foreground_ && !presentation_held(model_) && now_ms() - turn_start < kWorkSliceMs)
                present_step();
            const bool work = foreground_ && runner_.active();
            if (work && now_ms() - turn_start < kWorkSliceMs) {
                // Check elapsed time after every bounded step AND presentation. A slow step or
                // Toolbox copy can still overrun: measure the full turn, not just geometry.
                const auto slice_end = turn_start + kWorkSliceMs;
                auto step_start = now_ms();
                unsigned steps = 0;
                bool finished = false;
                do {
                    const auto band = runner_.step(*fb_, model_, kWorkUnitsPerStep);
                    auto step_end = now_ms();
                    max_step_ms_ = std::max(max_step_ms_, step_end - step_start);
                    if (band.band_ready) {
                        present(band.first_row, band.end_row);
                        step_end = now_ms();
                    }
                    // Only a finished job reports, with its own identity; an aborted one
                    // leaves its frame unfinished and unreported (#268).
                    if (const auto outcome = runner_.take_outcome()) {
                        finished = outcome->finished();
                        if (finished)
                            apply(RefinementFinished{outcome->generation, outcome->level});
                        break;
                    }
                    step_start = step_end;
                    EventRecord pending{};
                    if (++steps % 16 == 0 && EventAvail(everyEvent, &pending))
                        break; // dispatch queued input before spending another geometry budget
                } while (runner_.active() && step_start < slice_end);
                // The final snapshot includes the full settled overlays.
                if (finished && !runner_.active() && (dirty_ || shown_quick_ || bar_shown_) &&
                    !presentation_held(model_))
                    presentation_.request(model_.generation);
            }
            if (foreground_)
                max_turn_ms_ = std::max(max_turn_ms_, now_ms() - turn_start);
            // The settle: the refinement is done and shown. settle() takes its time, and is true
            // only the first time per refinement, so the title and log see each settle once.
            if (foreground_ && model_.stage == QualityStage::Refine && runner_.job() != nullptr &&
                !runner_.unfinished() && settle_.pending() &&
                !presentation_.pending(model_.generation) && !dirty_ && settle_.settle(now_ms())) {
                show_timing();
#ifdef GLOBE_TIMING_TITLE
                // After this turn's time is in max_turn_ms_; the next refinement resets it.
                log_settle();
#endif
            }
            Point pointer;
            GetMouse(&pointer);
            LocalToGlobal(&pointer);
            Rect mouse{pointer.v, pointer.h, static_cast<short>(pointer.v + 1),
                       static_cast<short>(pointer.h + 1)};
            RectRgn(mouse_region_, &mouse);
            EventRecord event{};
            WaitNextEvent(everyEvent, &event,
                          static_cast<long>(classic_wait_ticks(
                              now_ms(), next_wake(),
                              runner_.active() || (!presentation_held(model_) &&
                                                   presentation_.pending(model_.generation)),
                              foreground_)),
                          foreground_ ? mouse_region_ : nullptr);
            const auto time = now_ms();
            turn_start = time;
#ifdef GLOBE_TIMING_TITLE
            if (replay_interrupted(event))
                break;
#endif
            SetPortWindowPort(window_);
            Point local = event.where;
            GlobalToLocal(&local);
            if (event.what == osEvt && ((event.message >> 24) & 0xff) == kSuspendResumeMessage) {
                foreground_ = (event.message & kResumeFlag) != 0;
                if (!foreground_) {
                    // End an interrupted drag through update(), but retain terrain progress.
                    apply(PointerUp{time});
                    cursor_ = CursorIntent::Arrow;
                } else {
                    // The bitmap may have advanced before suspension. Re-present on resume.
                    dirty_ = true;
                    if (!redraw_ && !presentation_held(model_))
                        presentation_.request(model_.generation);
                }
            } else if (event.what == mouseDown) {
                WindowPtr hit = nullptr;
                const auto part = FindWindow(event.where, &hit);
                if (part == inMenuBar) {
                    refresh_menus();
                    quit = menu_selected(MenuSelect(event.where), time);
                    // The held menu is not an event-loop turn: do not count it.
                    turn_start = now_ms();
                } else if (hit == window_) {
                    if (part == inContent) {
                        if (FrontWindow() != window_)
                            SelectWindow(window_);
                        else if (sidebar_.contains(local)) {
                            const int row = sidebar_.mouse_down(local);
                            SetPortWindowPort(window_);
                            if (const auto pick = looks_pick(model_.terrain_style, row))
                                quit = apply(CommandIssued{time, *pick});
                        } else
                            quit = apply(PointerDown{time, double(local.h), double(local.v)});
                    } else if (part == inDrag) {
                        Rect limit{20, -32000, 32000, 32000};
                        DragWindow(window_, event.where, &limit);
                        SetPortWindowPort(window_);
                    } else if (part == inGoAway)
                        quit = TrackGoAway(window_, event.where);
                    else if (part == inGrow) {
                        Rect limit{120, static_cast<short>(Sidebar::kWidth + 160), 1201, 1601};
                        const auto size = GrowWindow(window_, event.where, &limit);
                        if (size) {
                            const int width = static_cast<unsigned long>(size) & 0xffffU;
                            const int height = (static_cast<unsigned long>(size) >> 16) & 0xffffU;
                            const int globe_width = width - Sidebar::kWidth;
                            if (buffers(globe_width, height)) {
                                SizeWindow(window_, width, height, true);
                                sidebar_.layout(static_cast<short>(width),
                                                static_cast<short>(height));
                                apply(Resize{globe_width, height});
                                InvalRect(&window_->portRect); // the sidebar moved: redraw it
                            } else if (resize_notice_.should_explain(
                                           window_->portRect.right - window_->portRect.left,
                                           window_->portRect.bottom - window_->portRect.top, width,
                                           height))
                                explain_resize_refusal(); // the alert's own sound is the beep
                            else
                                SysBeep(10); // no memory for the larger buffers: keep the old size
                        }
                    }
                } else if (hit && hit == prefs_window_.window()) {
                    if (part == inGoAway) {
                        if (TrackGoAway(hit, event.where))
                            prefs_window_.close();
                    } else if (part == inDrag) {
                        Rect limit{20, -32000, 32000, 32000};
                        DragWindow(hit, event.where, &limit);
                    } else if (part == inContent) {
                        if (FrontWindow() != hit)
                            SelectWindow(hit);
                        else {
                            SetPortWindowPort(hit);
                            Point inside = event.where;
                            GlobalToLocal(&inside);
                            if (const auto next = prefs_window_.mouse_down(inside))
                                set_preferences(*next, time);
                        }
                    }
                    SetPortWindowPort(window_);
                } else if (hit && find_ && hit == find_->window()) {
                    if (part == inGoAway) {
                        if (TrackGoAway(hit, event.where))
                            find_->close();
                    } else if (part == inDrag) {
                        Rect limit{20, -32000, 32000, 32000};
                        DragWindow(hit, event.where, &limit);
                    } else if (part == inContent) {
                        if (FrontWindow() != hit)
                            SelectWindow(hit);
                        else {
                            SetPortWindowPort(hit);
                            Point inside = event.where;
                            GlobalToLocal(&inside);
                            if (const auto chosen = find_->mouse_down(inside, event.when))
                                quit = choose_found(*chosen, time);
                        }
                    }
                    SetPortWindowPort(window_);
                } else if (hit && hit == about_.window()) {
                    if (part == inGoAway) {
                        if (TrackGoAway(hit, event.where))
                            about_.close();
                    } else if (part == inDrag) {
                        Rect limit{20, -32000, 32000, 32000};
                        DragWindow(hit, event.where, &limit);
                    } else if (part == inContent && FrontWindow() != hit)
                        SelectWindow(hit);
                    SetPortWindowPort(window_);
                } else if (part == inSysWindow)
                    SystemClick(&event, hit);
            } else if (event.what == mouseUp) {
                quit = apply(PointerUp{time});
            } else if ((event.what == keyDown || event.what == autoKey) &&
                       (event.modifiers & cmdKey)) {
                refresh_menus();
                // Command-= is Zoom In (the "+" key without Shift on a US keyboard).
                auto key_char = static_cast<CharParameter>(event.message & 0xff);
                if (key_char == '=')
                    key_char = '+';
                const long result = MenuKey(key_char);
                if (result != 0)
                    quit = menu_selected(result, time);
                turn_start = now_ms();
            } else if (event.what == keyDown || event.what == autoKey)
                quit = key(event.message, time);
            else if (event.what == updateEvt) {
                if (prefs_window_.window() &&
                    reinterpret_cast<WindowPtr>(event.message) == prefs_window_.window()) {
                    BeginUpdate(prefs_window_.window());
                    prefs_window_.draw();
                    EndUpdate(prefs_window_.window());
                    SetPortWindowPort(window_);
                } else if (find_ && find_->window() &&
                           reinterpret_cast<WindowPtr>(event.message) == find_->window()) {
                    BeginUpdate(find_->window());
                    find_->draw();
                    EndUpdate(find_->window());
                    SetPortWindowPort(window_);
                } else if (about_.window() &&
                           reinterpret_cast<WindowPtr>(event.message) == about_.window()) {
                    BeginUpdate(about_.window());
                    about_.draw();
                    EndUpdate(about_.window());
                    SetPortWindowPort(window_);
                } else if (reinterpret_cast<WindowPtr>(event.message) == window_) {
                    BeginUpdate(window_);
                    const auto repaint =
                        retained_repaint(presentation_held(model_),
                                         foreground_ && !presentation_.pending(model_.generation),
                                         presentation_.has_image());
                    if (repaint != RetainedRepaint::LeaveBackground)
                        copy(0, fb_->height(), repaint == RetainedRepaint::Convert);
                    sidebar_.draw();
                    EndUpdate(window_);
                }
            } else if (event.what == activateEvt) {
                if (reinterpret_cast<WindowPtr>(event.message) == window_) {
                    sidebar_.activate(event.modifiers & activeFlag);
                    sidebar_.draw();
                }
                if (!(event.modifiers & activeFlag))
                    apply(PointerUp{time});
            } else if (event.what != nullEvent && event.what != activateEvt &&
                       event.what != diskEvt && event.what != osEvt) {
                // Not an event this program knows (a scroll wheel, if the system sends one to a
                // non-Carbon program, would show up here): remember the code for the title.
                // Only the title is refreshed, so the code is visible; it is not a settle.
                settle_.unknown_event(static_cast<unsigned>(event.what));
                show_timing();
            }
            sidebar_.sync(model_.terrain_style); // the check follows the look, whoever changed it
            SetPortWindowPort(window_);
            // A one-pixel mouse region wakes on motion, even with no button held. No periodic poll.
            Point current;
            GetMouse(&current);
            const ScreenPoint position{double(current.h), double(current.v)};
            if (foreground_ && model_.dragging && !replaying() &&
                (position.x != model_.drag_last.x || position.y != model_.drag_last.y))
                apply(PointerMove{time, position.x, position.y});
            // Only the cheap hover test runs, and only when the pointer, view or selection moved:
            // the country pick that follows a click is the expensive one.
            const bool selected = focused_country(model_.selection).has_value();
            if (!hover_valid_ || position.x != hover_at_.x || position.y != hover_at_.y ||
                selected != hover_.selection || generation_seen_ != model_.generation) {
                hover_ = {selected,
                          overlays_.clickable_at(model_.camera, position, model_.selection,
                                                 model_.view.measuring)};
                hover_at_ = position;
                generation_seen_ = model_.generation;
                hover_valid_ = true;
            }
            const auto target = hover_;
            const bool over_globe = position.x < sidebar_.left();
            const auto intent = FrontWindow() == window_ && over_globe
                                    ? cursor_for(model_, position, target)
                                    : CursorIntent::Arrow;
            if (foreground_ && intent != cursor_) {
                cursor_ = intent;
                set_classic_cursor(intent);
            }
        }
#ifdef GLOBE_TIMING_TITLE
        log_quit();
#endif
    }

  private:
#ifdef GLOBE_TIMING_TITLE
    // The trace replay (#381). A replay needs the log, or its run would leave no evidence.
    void load_replay() {
        if (!log_file_.on())
            return;
        const TraceReplayFile file = read_trace_replay(log_file_);
        ReplayCheck check{file.status, 0, 0, 0};
        if (file.status == ReplayStatus::Ready)
            check = replay_.load(file.text);
        window_check_ = check.window;
        replay_refused_ = check.status != ReplayStatus::NoTrace && !replay_.active();
        log_replay_record(
            log_, since_launch(), check, file.text.size(),
            crc32(reinterpret_cast<const std::uint8_t*>(file.text.data()), file.text.size()));
        log_write();
    }
    bool replaying() const { return replay_.active(); }
    bool shown_frame_settled() const {
        EventRecord update{};
        return replay_settled(model_,
                              {foreground_, runner_.unfinished(), redraw_, dirty_, shown_quick_,
                               bar_shown_, presentation_.pending(model_.generation),
                               settle_.pending(), EventAvail(updateMask, &update) != 0});
    }
    // One replay step at the top of a turn, after any owed render. True when the program should
    // quit: the replay ended, or a trace is there but was refused.
    bool replay_turn() {
        if (replay_refused_)
            return true;
        if (!replaying() || redraw_)
            return false;
        if (uncovering_) {
            EventRecord update{};
            if (EventAvail(updateMask, &update))
                return false; // the Toolbox still owes the repaint that is being checked
            uncovering_ = false;
            check_window(WindowMoment::Uncovered, uncovered_line_);
        }
        const ReplayStep step = replay_.poll(now_ms(), replay_.waiting() && shown_frame_settled());
        if (step.msg) {
            if (std::holds_alternative<Repaint>(*step.msg)) {
                // An uncover: let the Toolbox send the update event, as a real one would.
                Rect globe{0, 0, static_cast<short>(fb_->height()),
                           static_cast<short>(fb_->width())};
                SetPortWindowPort(window_);
                // While refinement is on its way to the screen the picture may rightly change.
                uncovering_ = window_check_ && (presentation_held(model_) || shown_frame_settled());
                if (uncovering_) {
                    uncovered_line_ = step.line;
                    check_window(WindowMoment::Covering, step.line);
                    PaintRect(&globe); // really lose the pixels, so a repaint that is short shows
                    check_window(WindowMoment::Damaged, step.line);
                }
                InvalRect(&globe);
            } else if (window_check_ && std::holds_alternative<FindChosen>(*step.msg)) {
                check_window(WindowMoment::Finding, step.line);
                apply(*step.msg);
                // While the new view's render is owed, nothing may show yet (#421).
                check_window(WindowMoment::Found, step.line);
            } else if (const auto* size = std::get_if<Resize>(&*step.msg))
                resize_window(*size);
            else
                apply(*step.msg);
        }
        if (step.country_names && country_names_available())
            apply(SetShown{Shown::CountryNames, *step.country_names});
        if (step.wait) {
            log_wait_record(log_, since_launch(), *step.wait, model_);
            if (window_check_ && step.wait->settled)
                check_window(WindowMoment::Settled, step.line);
            if (!replaying())
                log_replay_end_record(log_, since_launch(), replay_);
            log_write(); // between measured refinements: the last one settled, or never will
        }
        return !replaying();
    }
    // Reads the globe back from the window and logs it; a pair is compared as it is logged.
    void check_window(WindowMoment moment, std::size_t line) {
        const bool compares = window_moment_compares(moment);
        auto& rows = compares ? window_after_ : window_before_;
        const auto start = monotonic_ns();
        const bool read = read_window(window_, fb_->width(), fb_->height(), rows);
        log_window_record(log_, since_launch(),
                          {moment, line, presentation_held(model_), redraw_, fb_->width()}, read,
                          rows, window_before_, (monotonic_ns() - start) / 1000);
        log_write();
    }
    // As the size box does. Refused for want of memory, the window keeps its size, and the state
    // at the next wait says so.
    void resize_window(const Resize& size) {
        if (!buffers(size.width, size.height))
            return;
        const auto width = static_cast<short>(size.width + Sidebar::kWidth);
        const auto height = static_cast<short>(size.height);
        SizeWindow(window_, width, height, true);
        sidebar_.layout(width, height);
        apply(size);
        InvalRect(&window_->portRect); // the sidebar moved: redraw it
    }
    // Real input during a replay would mix with the trace. A press, a key or a switch to another
    // program ends the replay (true); a button coming up or a key repeating is only swallowed.
    bool replay_interrupted(EventRecord& event) {
        if (!replaying())
            return false;
        const bool deactivated = event.what == activateEvt && !(event.modifiers & activeFlag);
        const bool suspended = event.what == osEvt &&
                               ((event.message >> 24) & 0xff) == kSuspendResumeMessage &&
                               !(event.message & kResumeFlag);
        if (event.what == mouseDown || event.what == keyDown || deactivated || suspended) {
            replay_.interrupt();
            log_replay_end_record(log_, since_launch(), replay_);
            return true;
        }
        if (event.what == mouseUp || event.what == autoKey)
            event.what = nullEvent;
        return false;
    }
    // The application's own wake or the replay's next step, whichever is first; 0 is none.
    std::uint64_t next_wake() const {
        if (!replaying())
            return wake_;
        const auto now = now_ms();
        const auto step = std::max<std::uint64_t>(
            1, replay_.wake_ms(now, replay_.waiting() && shown_frame_settled()));
        return wake_ ? std::min(wake_, step) : step;
    }
    TraceReplay replay_;
    bool replay_refused_ = false;
    bool window_check_ = false, uncovering_ = false; // the trace asks; an uncover is under way
    std::size_t uncovered_line_ = 0;
    WindowRows window_before_, window_after_;
    // The evidence log (#254). Lines are queued while measuring and written only here: at launch
    // before any refinement, after a settle's numbers are taken, and at quit. If the file cannot be
    // written the program goes on and the title says "log off".
    std::uint64_t since_launch() const { return now_ms() - launch_ms_; }
    void log_write() {
        const bool was_on = log_file_.on();
        log_file_.append(log_.pending());
        log_.clear_pending();
        if (was_on && !log_file_.on())
            show_timing();
    }
    void log_launch(int pane_width, int pane_height) {
        launch_ms_ = now_ms();
        log_.start(unix_seconds(), static_cast<std::uint32_t>(monotonic_ns() / 1000));
        log_file_.open();
        long system = 0;
        if (Gestalt(gestaltSystemVersion, &system) != noErr)
            system = 0;
        const GDHandle device = GetMainDevice();
        const Rect screen = (*device)->gdRect;
        auto record = log_.record("launch");
        record.text("revision", kBuildRevision)
            .text("version", kVersion)
            .flag("timing_build", true)
            .text("name_turns", GLOBE_TEXT(GLOBE_NAME_TURNS))
            .number("system_version", static_cast<std::uint32_t>(system))
            .number("screen_width", static_cast<std::uint64_t>(screen.right - screen.left))
            .number("screen_height", static_cast<std::uint64_t>(screen.bottom - screen.top))
            .number("screen_depth", static_cast<std::uint64_t>((**(*device)->gdPMap).pixelSize))
            .number("pane_width", static_cast<std::uint64_t>(pane_width))
            .number("pane_height", static_cast<std::uint64_t>(pane_height))
            .number("partition_bytes", log_file_.partition())
            .number("free_bytes", static_cast<std::uint64_t>(FreeMem()));
        log_.commit(record);
        log_write();
    }
    void log_settle() {
        log_settle_record(log_, since_launch(), settle_,
                          {copy_ms_, max_turn_ms_, max_step_ms_, present_bands_, last_label_count_,
                           last_city_count_, model_.camera.width, model_.camera.height});
        ++settles_logged_;
        log_write();
    }
    // Memory only, at release: the next settle or wait writes it, never a turn of the drag.
    void log_drag() {
        log_drag_record(log_, since_launch(),
                        {model_.view.country_names && country_names_available(), kDragLabelCadence,
                         drag_frames_, drag_frame_total_us_, drag_frame_max_us_, drag_label_frames_,
                         drag_label_placements_, drag_label_placement_us_, drag_label_draw_us_});
        ++drags_logged_;
    }
    void log_quit() {
        auto record = log_.record("quit");
        record.number("t_ms", since_launch())
            .number("settles", settles_logged_)
            .number("drags", drags_logged_)
            .number("dropped", log_.dropped());
        log_.commit(record);
        log_write();
    }
    TimingLog log_;
    TimingLogFile log_file_;
    std::uint64_t launch_ms_ = 0;
    unsigned settles_logged_ = 0, drags_logged_ = 0;
#else
    static constexpr bool replaying() { return false; }
    std::uint64_t next_wake() const { return wake_; }
#endif
    // Called after GrowWindow has finished tracking. ParamText copies the text into Dialog Manager
    // storage; the alert resources are purgeable and the failed allocations are already released.
    void explain_resize_refusal() {
        unsigned char text[256];
        const std::string_view message = tr(Str::ResizeNeedsMemory);
        const auto length = std::min<std::size_t>(message.size(), 255);
        text[0] = static_cast<unsigned char>(length);
        std::memcpy(text + 1, message.data(), length);
        ParamText(text, "\p", "\p", "\p");
        NoteAlert(kResizeMemoryAlert, nullptr);
        SetPortWindowPort(window_);
    }
    bool buffers(int width, int height) {
        auto fb = Framebuffer::create(width, height);
        if (!fb)
            return false;
        Rect rect{0, 0, static_cast<short>(height), static_cast<short>(width)};
        GWorldPtr next = nullptr;
        if (NewGWorld(&next, 16, &rect, nullptr, nullptr, 0) != 0 || !next)
            return false;
        runner_.cancel(nullptr, model_.camera);
        presentation_.cancel();
        if (world_)
            DisposeGWorld(world_);
        world_ = next;
        presentation_.invalidate_image();
        fb_ = std::move(fb);
        return true;
    }
    // Coalesce updates while a stable GWorld snapshot is submitted in bounded row ranges.
    void present(int, int) {
        dirty_ = true;
        if (foreground_ && !presentation_held(model_))
            presentation_.request(model_.generation);
    }
    void present_step() {
        if (presentation_.needs_capture(model_.generation)) {
            if (!capture()) {
                presentation_.cancel();
                dirty_ = true; // retry on a later event/update, never busy-spin on a failed lock
                return;
            }
            presentation_.begin(model_.generation, fb_->height());
            dirty_ = false;
            return; // conversion and submission never share the same turn
        }
        if (presentation_.active(model_.generation)) {
            const int first = presentation_.first(), end = presentation_.end();
            const auto copy_start = now_ms();
            if (copy(first, end, false)) {
                presentation_.tune(end - first, now_ms() - copy_start, kPresentSliceMs);
                presentation_.submitted(model_.generation);
                ++present_bands_;
            } else {
                presentation_.cancel();
                dirty_ = true;
            }
        }
    }
    bool capture() {
        const auto start = now_ms();
        presentation_.invalidate_image();
        const auto pix = GetGWorldPixMap(world_);
        if (!LockPixels(pix))
            return false;
        const PixelFormat format{16, 0x7c00, 0x03e0, 0x001f, true};
        const auto stride = static_cast<std::uint16_t>((**pix).rowBytes) & 0x3fffU;
        const bool settled = frame_settled(model_, runner_.unfinished());
        scale_label_.sync(model_.camera, fb_->width(), model_.prefs.units);
        shown_.set_scale_label(scale_label_.bitmap());
        shown_.set_scale_units(model_.prefs.units);
        const auto& shown =
            shown_.begin(overlays_, *fb_, model_.camera, unix_seconds(), settled,
                         bar_progress(model_, runner_.job()), model_.selection, model_.view);
        shown_quick_ = shown_.quick();
        bar_shown_ = shown_.bar();
        const bool ok = convert_pixels(
            shown, format, reinterpret_cast<std::uint8_t*>(GetPixBaseAddr(pix)), stride);
        shown_.end();
        if (ok) { // the names go into the snapshot, so its row slices carry them
            draw_names_into_world(0, fb_->height());
            presentation_.captured_image();
        }
        UnlockPixels(pix); // no locked handles survive a yield
        copy_ms_ += now_ms() - start;
        return ok;
    }
    // With GLOBE_TIMING_TITLE (cmake -DGLOBE_TIMING_TITLE=ON, for measurement builds) the window
    // title reports the last settle: first refine step to last, and time spent copying. Release
    // builds keep the plain title "Poodle Earth". It only shows the numbers; SettleTimer::settle
    // takes the settle time.
    void show_timing() {
#ifdef GLOBE_TIMING_TITLE
        // Bounded at 255 characters (pascal_title.hpp): a long title is cut, never overrun.
        PascalTitle title;
        timing_title(title, {present_bands_,
                             settle_.settled_ms(),
                             copy_ms_,
                             max_turn_ms_,
                             max_step_ms_,
                             last_label_count_,
                             last_city_count_,
                             label_placements_,
                             max_place_us_,
                             names_us_,
                             settle_.last_unknown(),
                             settle_.unknown_count(),
                             log_file_.on(),
                             terrain_refusals_,
                             drag_label_frames_,
                             drag_label_placements_,
                             drag_label_placement_us_,
                             drag_label_draw_us_,
                             drag_frames_,
                             drag_frame_total_us_,
                             drag_frame_max_us_,
                             kDragLabelCadence});
        SetWTitle(window_, title.str255());
#endif
    }
    // Resolve on use so menu availability and drawing share the installed-font policy.
    static short country_name_font() {
        short family = 0;
        GetFNum("\pHelvetica", &family);
        if (!family)
            GetFNum("\pGeneva", &family); // human labels stay sans; Palatino is for terrain
        return family;
    }
    bool country_names_available() const {
        return !country_labels_.empty() && country_name_font() != 0;
    }
    bool city_names_available() const { return !place_labels_.empty() && country_name_font() != 0; }
    // Places the labels for the current view into placed_labels_ unless the cached placement has
    // this key; returns true when it placed. The port's font must be `family`, srcOr; this sets
    // the face and size for each pass. The font family number stands for the font roles.
    bool place_map_labels(short family, bool countries, bool cities) {
        const auto key =
            label_placement_key(model_, countries, cities, static_cast<std::uint16_t>(family));
        if (placement_.valid_for(key))
            return false;
        reattached_ = false;
        const NameSources sources{country_labels_, places_ ? &*places_ : nullptr, place_labels_,
                                  place_scene_ ? &*place_scene_ : nullptr,
                                  country_scene_ ? &*country_scene_ : nullptr};
        // Cadence experiment (#346): between selections, the names chosen last follow the globe.
        if (country_labels_during_drag(model_) && placement_in_drag_ && placement_.key &&
            same_label_inputs(*placement_.key, key) &&
            !drag_selection_due(drag_frames_since_selection_, kDragLabelCadence)) {
            placement_ = reattach_map_names(label_camera_, model_.camera, sources, placement_,
                                            placed_labels_);
            placement_.key = key;
            label_camera_ = model_.camera;
            last_label_count_ = placement_.countries;
            last_city_count_ = placement_.large_cities + placement_.small_cities;
            ++drag_frames_since_selection_;
            reattached_ = true;
            return true;
        }
        // During a held drag, the country names the previous frame showed are placed first, so a
        // name keeps its place instead of flickering as neighbours, dots and the cap shift (#346).
        const std::size_t kept =
            country_labels_during_drag(model_)
                ? previous_country_candidates(placement_, placed_labels_, kept_countries_)
                : 0;
        hold_name_forms(country_labels_during_drag(model_), placement_in_drag_, placement_,
                        placed_labels_, longest_forms_);
        placement_.clear();
        FontInfo info;
        const auto measure = [](void* context, std::string_view text,
                                LabelRole) -> std::optional<LabelMetrics> {
            const auto& metrics = *static_cast<const FontInfo*>(context);
            return LabelMetrics{
                -1,
                TextWidth(const_cast<char*>(text.data()), 0, static_cast<short>(text.size())) + 1,
                metrics.ascent + 1, metrics.descent + 1};
        };
        // Countries in bold 10, large cities in plain 10, the rest in plain 9.
        const auto use_face = [](void* context, NameFace face) -> void* {
            TextFace(face == NameFace::country ? bold : normal);
            TextSize(face == NameFace::small_city ? 9 : 10);
            GetFontInfo(static_cast<FontInfo*>(context));
            return context;
        };
        placement_ = place_map_names(
            model_.camera, sources, selected_place(model_.selection),
            {.countries = countries,
             .cities = cities,
             .reserve_cities = model_.view.city_names && country_labels_during_drag(model_),
             .longest_forms = longest_forms_,
             .turns = kNameTurns},
            {use_face, &info, measure}, std::span<const std::size_t>(kept_countries_).first(kept),
            name_buffers_, placed_labels_);
        placement_.key = key;
        label_camera_ = model_.camera;
        placement_in_drag_ = country_labels_during_drag(model_);
        drag_frames_since_selection_ = 0;
        last_label_count_ = placement_.countries;
        last_city_count_ = placement_.large_cities + placement_.small_cities;
        ++label_placements_;
        return true;
    }
    // Country names follow active drags; after release, country names and city names beside their
    // dots appear from the first Refine frame. Cities never cover a country label; both obey caps.
    // Drawn into the GWorld, clipped to rows [first, end) that were just converted into it, so
    // every CopyBits slice and update event carries them and no copy erases them from the window
    // (#256: drawing on the window flickered during refinement on the G4). Places once per view.
    // The GWorld's pixels must be locked.
    void draw_names_into_world(int first, int end) {
        const bool drag = country_labels_during_drag(model_);
        const bool ready = labels_ready(model_);
        const short family = country_name_font();
        // The placed names stay up, as placed, while they still fit the view: a released drag's
        // names (#396), or all the names of a view that is only being redrawn. They are
        // never placed again under the new generation.
        const bool keep = family && released_names_.keep(model_) &&
                          placement_.still_wanted(model_.view.country_names, model_.view.city_names,
                                                  static_cast<std::uint16_t>(family));
        const bool countries =
            model_.view.country_names && !country_labels_.empty() && (ready || drag || keep);
        const bool cities = model_.view.city_names && places_ && !place_labels_.empty() &&
                            (ready || keep || (kDragCities && drag));
        if ((!countries && !cities) || first >= end)
            return;
        if (!family)
            return;
        const auto t0 = monotonic_ns();
        CGrafPtr old_port = nullptr;
        GDHandle old_device = nullptr;
        GetGWorld(&old_port, &old_device);
        SetGWorld(world_, nullptr);
        Rect rows{static_cast<short>(first), 0, static_cast<short>(end),
                  static_cast<short>(fb_->width())};
        ClipRect(&rows);
        TextFont(family);
        TextMode(srcOr);
        const auto place_t0 = monotonic_ns();
        if (!keep && place_map_labels(family, countries, cities)) {
            max_place_us_ =
                std::max<std::uint64_t>(max_place_us_, (monotonic_ns() - place_t0) / 1000);
            if (drag) {
                // Placement count: full selections only; reattached frames are F - P.
                if (!reattached_)
                    ++drag_label_placements_;
                drag_label_placement_us_ += (monotonic_ns() - place_t0) / 1000;
            }
        }
        const auto draw_t0 = monotonic_ns();
        RGBColor white{0xffff, 0xffff, 0xffff}, black{0, 0, 0};
        const auto draw = [&](std::span<const PlacedLabel> labels,
                              std::span<const LabelCandidate> source) {
            for (const auto& label : labels) {
                if (!label_meets_rows(label.box, first, end))
                    continue;
                std::array<LabelRun, kMaxLabelLines> runs;
                const auto n =
                    label_runs(label, label_form(source[label.candidate], label.form), runs);
                for (std::size_t i = 0; i < n; ++i) {
                    const auto& run = runs[i];
                    const auto size = static_cast<short>(run.text.size());
                    RGBForeColor(&white);
                    MoveTo(static_cast<short>(run.x + 1), static_cast<short>(run.y + 1));
                    DrawText(const_cast<char*>(run.text.data()), 0, size);
                    RGBForeColor(&black);
                    MoveTo(static_cast<short>(run.x), static_cast<short>(run.y));
                    DrawText(const_cast<char*>(run.text.data()), 0, size);
                }
            }
        };
        // Countries in bold 10, large cities in plain 10, the rest in plain 9.
        const std::span<const PlacedLabel> placed_labels(placed_labels_);
        const auto large_at = placement_.countries;
        const auto small_at = large_at + placement_.large_cities;
        TextFace(bold);
        TextSize(10);
        draw(placed_labels.first(placement_.countries), country_labels_);
        TextFace(normal);
        draw(placed_labels.subspan(large_at, placement_.large_cities), place_labels_);
        TextSize(9);
        draw(placed_labels.subspan(small_at, placement_.small_cities), place_labels_);
        Rect all{0, 0, static_cast<short>(fb_->height()), static_cast<short>(fb_->width())};
        ClipRect(&all);
        SetGWorld(old_port, old_device);
        names_us_ += (monotonic_ns() - t0) / 1000;
        if (drag) {
            ++drag_label_frames_;
            drag_label_draw_us_ += (monotonic_ns() - draw_t0) / 1000;
        }
    }
    bool copy(int first, int end, bool convert = true) {
        if (!world_ || !fb_ || (!convert && !presentation_.has_image()))
            return false;
        if (convert) {
            presentation_.cancel(); // synchronous moving frame replaces any queued old snapshot
            presentation_.invalidate_image();
        }
        const auto copy_t0 = now_ms();
        struct Timer {
            std::uint64_t& total;
            std::uint64_t t0;
            ~Timer() { total += now_ms() - t0; }
        } timer{copy_ms_, copy_t0};
        const auto pix = GetGWorldPixMap(world_);
        if (!LockPixels(pix)) {
            presentation_.invalidate_image();
            return false;
        }
        const PixelFormat format{16, 0x7c00, 0x03e0, 0x001f, true};
        const auto stride = static_cast<std::uint16_t>((**pix).rowBytes) & 0x3fffU;
        // Overlays (night, measure, focused country) go on a copy; the frame itself is
        // untouched. Frames that move or are still refining get the cheap overlays; the settled
        // one the full.
        bool converted = true;
        if (convert) { // else the rows were converted by capture(); only submit them
            const bool settled = frame_settled(model_, runner_.unfinished());
            scale_label_.sync(model_.camera, fb_->width(), model_.prefs.units);
            shown_.set_scale_label(scale_label_.bitmap());
            shown_.set_scale_units(model_.prefs.units);
            const auto& shown =
                shown_.begin(overlays_, *fb_, model_.camera, unix_seconds(), settled,
                             bar_progress(model_, runner_.job()), model_.selection, model_.view);
            shown_quick_ = shown_.quick();
            bar_shown_ = shown_.bar();
            converted = convert_pixel_rows(shown, format,
                                           reinterpret_cast<std::uint8_t*>(GetPixBaseAddr(pix)),
                                           stride, first, end);
            shown_.end();
            if (converted) {
                draw_names_into_world(first, end);
                if (first == 0 && end == fb_->height())
                    presentation_.captured_image();
            }
        }
        if (converted) {
            SetPortWindowPort(window_);
            Rect rect{static_cast<short>(first), 0, static_cast<short>(end),
                      static_cast<short>(fb_->width())};
            CopyBits(reinterpret_cast<BitMap*>(*pix), &window_->portBits, &rect, &rect, srcCopy,
                     nullptr);
            if (convert)
                dirty_ = false;
        }
        UnlockPixels(pix);
        return converted;
    }
    bool apply(const Msg& msg) {
        if (std::holds_alternative<PointerDown>(msg)) {
            drag_label_frames_ = drag_label_placements_ = 0;
            drag_label_placement_us_ = drag_label_draw_us_ = 0;
            drag_frames_ = 0;
            drag_frame_total_us_ = drag_frame_max_us_ = 0;
        }
        const bool pointer_up = std::holds_alternative<PointerUp>(msg);
        const bool release_drag_labels =
            pointer_up && country_labels_during_drag(model_) &&
            ((model_.view.country_names && country_names_available()) ||
             (kDragCities && model_.view.city_names && city_names_available()));
        const auto stage = model_.stage;
        const bool was_held = presentation_held(model_);
        const Camera camera = model_.camera;
        const auto generation = model_.generation;
        const bool names_up = released_names_.up(
            model_, placement_.key ? std::optional(placement_.key->generation) : std::nullopt);
        const Effects fx = update(model_, msg);
        released_names_.redrawn(model_, camera, generation, names_up);
        if (fx.cancel_refinement) {
            presentation_.cancel(); // before the runner: no row slice may outlive its frame
            runner_.cancel(fb_ ? &*fb_ : nullptr, model_.camera);
        }
        if (fx.refine && stage != QualityStage::Refine) {
            settle_.start(now_ms());
            copy_ms_ = 0;
            present_bands_ = 0;
            max_turn_ms_ = max_step_ms_ = 0;
            max_place_us_ = names_us_ = 0;
            if (!presentation_held(model_))
                dirty_ = false;
        }
        if (fx.refine) {
            if (!runner_.start(model_, fb_ ? &*fb_ : nullptr, &*terrain_)) {
                ++terrain_refusals_; // a wiring fault: counted in timing builds' title, no alert
#ifdef GLOBE_TIMING_TITLE
                // A refused job never settles, so nothing else would refresh the title. Once per
                // refused start; the bands and times it shows are the refused job's (none).
                show_timing();
#endif
            }
        }
        redraw_ |= fx.redraw;
        if (fx.measured) {
            help_shown_ = false;
            sidebar_.show(overlays_.measure_card(model_.view, model_.prefs.units));
            SetPortWindowPort(window_);
        }
        if (fx.recompose)
            reshow(); // after a job started and the redraw is noted: see Effects::recompose
        if (fx.relabel && fb_)
            present(0, fb_->height()); // the names go into the next snapshot
        if (fx.redraw && model_.stage_needs_time)
            apply(Tick{now_ms()}); // an accepted Resize carries no time: start the settle clock
        else if (fx.wake_after_ms)
            wake_ = now_ms() + fx.wake_after_ms;
#ifdef GLOBE_TIMING_TITLE
        if (pointer_up && was_held && drag_frames_ != 0)
            log_drag();
#endif
        if (pointer_up) {
            // The drag's names stay up until the released view's labels are ready (#396).
            released_names_.released(
                model_,
                release_drag_labels &&
                    placement_.still_wanted(model_.view.country_names, model_.view.city_names,
                                            static_cast<std::uint16_t>(country_name_font())));
            // The capture carries the drag's names, so it no longer fits the released view. The
            // working frame can already contain some or all of the refinement.
            if (release_drag_labels && !redraw_)
                dirty_ = true;
            if (retained_publish_on_release(was_held, model_.stage == QualityStage::Moving, dirty_,
                                            redraw_, foreground_))
                presentation_.request(model_.generation);
        }
        if (fx.pick)
            pick(fx.pick_at);
        return fx.quit;
    }
    // A click that waited out the double-click window: pick, show a card, and draw the overlay.
    void pick(ScreenPoint at) {
        const auto picked = overlays_.click(model_.camera, at, model_.selection, sidebar_.card());
        if (const auto card = overlays_.take_card()) {
            help_shown_ = false;
            sidebar_.show(*card);
            SetPortWindowPort(window_);
        }
        if (picked)
            apply(PickResolved{*picked}); // shows the frame again when the selection changed
    }
    // A Find result (#393): its card, then FindChosen, which selects it and turns the globe to
    // centre it at the current zoom. Interim: no Back history yet (docs/design/find-index.md).
    // The choice dismisses Find, which would otherwise cover the place on a small screen. The next
    // turn renders the new view before it takes the update event for the uncovered area.
    bool choose_found(Selection chosen, std::uint64_t time) {
        const Countries* countries = countries_ ? &*countries_ : nullptr;
        const Places* places = places_ ? &*places_ : nullptr;
        if (chosen.kind == Selection::Kind::Country && countries)
            sidebar_.show(country_card(*countries, chosen.index, find_card_lines_));
        else if (chosen.kind == Selection::Kind::Place && places)
            sidebar_.show(place_card(*places, chosen.index, find_card_lines_));
        else
            return false;
        help_shown_ = false;
        if (find_)
            find_->close(); // hidden, not disposed: opening it again shows the same search
        SetPortWindowPort(window_);
        return apply(FindChosen{time, chosen, find_anchor(chosen, countries, places)});
    }
    // Shows the current frame again (an overlay changed); no render, no refine.
    void reshow() {
        const auto action = retained_reshow(presentation_held(model_), redraw_);
        if (action == RetainedReshow::Defer)
            dirty_ = true;
        else if (action == RetainedReshow::Convert && fb_)
            copy(0, fb_->height());
    }
    // An overlay or window the front end handles itself, from a shortcut key or a menu item.
    void overlay(KeyBinding::Overlay which) {
        if (which == KeyBinding::Overlay::Night) {
            apply(SetShown{Shown::Night, !model_.view.night});
        } else if (which == KeyBinding::Overlay::Measure) {
            hover_valid_ = false; // measuring makes the whole globe clickable
            if (help_shown_ && measure_replaces_help(which, !model_.view.measuring))
                toggle_help(false);
            apply(SetShown{Shown::Measure, !model_.view.measuring});
        } else if (which == KeyBinding::Overlay::Help) {
            toggle_help(!help_shown_);
        }
    }
    // The controls list takes the information pane, as a card; hiding it (or any new card) puts
    // the blank card back. Same text as the X11 front end's for the keys both have.
    void toggle_help(bool show) {
        help_shown_ = show;
        sidebar_.show(show ? help_card(Frontend::ClassicMac) : nothing_selected_card());
        SetPortWindowPort(window_);
    }
    // Check marks and dimming for the menu about to be shown; the model is the only state.
    void refresh_menus() {
        if (const MenuHandle view = GetMenuHandle(kViewMenu)) {
            const bool names_available = country_names_available();
            const bool city_available = city_names_available();
            for (short item = 1; item <= kViewItemCount; ++item) {
                const auto s =
                    item == kCountryNamesItem
                        ? MenuItemState{names_available,
                                        names_available && model_.view.country_names}
                    : item == kCityNamesItem
                        ? MenuItemState{city_available, city_available && model_.view.city_names}
                        : view_item_state(model_, item);
                if (s.enabled)
                    EnableItem(view, item);
                else
                    DisableItem(view, item);
                CheckItem(view, item, s.checked);
            }
        }
        // Close is for the About and Preferences windows (or a desk accessory) in front; the globe
        // window leaves the program through Quit.
        const WindowPtr front = FrontWindow();
        if (const MenuHandle file = GetMenuHandle(kFileMenu)) {
            if (front != nullptr && front != window_)
                EnableItem(file, kCloseItem);
            else
                DisableItem(file, kCloseItem);
        }
        // Edit is for desk accessories, except Copy, which copies the information card.
        const bool accessory = front != nullptr && GetWindowKind(front) < 0;
        if (const MenuHandle edit = GetMenuHandle(kEditMenu)) {
            for (short item = 1; item <= 6; ++item) {
                if (accessory || item == kCopyItem)
                    EnableItem(edit, item);
                else
                    DisableItem(edit, item);
            }
        }
    }
    // A MenuSelect/MenuKey result: the menu id in the high word, the item in the low. Returns true
    // to quit.
    bool menu_selected(long result, std::uint64_t time) {
        const short menu = static_cast<short>(result >> 16);
        const short item = static_cast<short>(result & 0xffff);
        bool quit = false;
        if (menu == kAppleMenu && item > kHelpItem + 1) {
            unsigned char name[256];
            GetMenuItemText(GetMenuHandle(kAppleMenu), item, name);
            OpenDeskAcc(name);
            SetPortWindowPort(window_);
        } else if (menu == kEditMenu && item == kFindItem) {
            if (find_)
                find_->open();
            SetPortWindowPort(window_);
        } else if (menu == kEditMenu && item == kPreferencesItem) {
            prefs_window_.open(model_.prefs);
            SetPortWindowPort(window_);
        } else if (menu == kEditMenu && item == kCopyItem && !accessory_in_front()) {
            copy_card();
        } else if (menu == kEditMenu) {
            SystemEdit(item - 1);
        } else if (menu == kViewMenu && item == kCountryNamesItem && country_names_available()) {
            apply(SetShown{Shown::CountryNames, !model_.view.country_names});
        } else if (menu == kViewMenu && item == kCityNamesItem && city_names_available()) {
            apply(SetShown{Shown::CityNames, !model_.view.city_names});
        } else {
            const auto choice = menu_choice(menu, item, model_.terrain_style);
            if (choice.about)
                show_about();
            else if (choice.help)
                toggle_help(true);
            else if (choice.close)
                close_front();
            else if (choice.command)
                quit = apply(CommandIssued{time, *choice.command});
            else
                overlay(choice.overlay);
        }
        HiliteMenu(0);
        return quit;
    }
    // File > Close: hides the About or Preferences window in front, or closes a desk accessory.
    void close_front() {
        const WindowPtr front = FrontWindow();
        if (front == nullptr || front == window_)
            return;
        if (front == about_.window())
            about_.close();
        else if (front == prefs_window_.window())
            prefs_window_.close();
        else if (find_ && front == find_->window())
            find_->close();
        else if (GetWindowKind(front) < 0)
            CloseDeskAcc(GetWindowKind(front));
        SetPortWindowPort(window_);
    }
    bool accessory_in_front() const {
        const WindowPtr front = FrontWindow();
        return front != nullptr && GetWindowKind(front) < 0;
    }
    // Copy Information: the whole card shown, as TEXT on the scrap (lines separated by CR).
    void copy_card() {
        char text[1024];
        const auto length = card_text(sidebar_.card(), text, sizeof text, '\r');
        ZeroScrap();
        PutScrap(static_cast<long>(length), 'TEXT', text);
    }
    // Preferences go through update() like any other state; the text and windows follow the Model.
    void set_preferences(const Preferences& next, std::uint64_t) {
        apply(SetPreferences{next});
        reshow(); // the scale on the map follows the units
        prefs_window_.sync(model_.prefs);
        SetPortWindowPort(window_);
    }
    void show_about() {
        about_.open();
        SetPortWindowPort(window_);
    }
    bool key(unsigned long message, std::uint64_t time) {
        // Find in front takes the typing (#393).
        if (find_ && FrontWindow() == find_->window()) {
            const auto chosen = find_->key(message);
            SetPortWindowPort(window_);
            return chosen ? choose_found(*chosen, time) : false;
        }
        // The About and Preferences windows take no globe shortcuts, and a bare Q or Escape must
        // not quit: Quit is Command-Q.
        if (FrontWindow() != window_)
            return false;
        const auto code = (message >> 8) & 0xff;
        const auto ch = static_cast<int>(message & 0xff);
        if (ch == 27 && help_shown_) { // Escape hides Help; it never quits here
            toggle_help(false);
            return false;
        }
        // Arrow and Page keys are decoded here (ADB codes); typed characters go through the shared
        // table so both front ends bind the same shortcuts.
        std::optional<Command> command;
        if (code == 0x7b)
            command = Command::Left;
        else if (code == 0x7c)
            command = Command::Right;
        else if (code == 0x7d)
            command = Command::Down;
        else if (code == 0x7e)
            command = Command::Up;
        else if (code == 0x74) // Page Up: wheel drivers (USB Overdrive and the like) send it
            command = Command::ZoomIn;
        else if (code == 0x79) // Page Down
            command = Command::ZoomOut;
        const auto binding = binding_for_char(ch);
        if (!command)
            command = binding.command;
        if (command == Command::Quit)
            return false;
        if (command)
            return apply(CommandIssued{time, *command});
        overlay(binding.overlay);
        return false;
    }
    WindowPtr window_ = nullptr;
    GWorldPtr world_ = nullptr;
    RgnHandle mouse_region_ = nullptr;
    Model model_ = initial_model(640, 480);
    std::optional<Scene> scene_;
    std::optional<LandClasses> classes_;
    std::optional<TerrainScene> terrain_;
    std::optional<Countries> countries_;
    std::optional<CountryScene> country_scene_;
    std::vector<LabelCandidate> country_labels_;
    std::vector<std::uint8_t> longest_forms_; // see hold_name_forms
    std::vector<LabelCandidate> place_labels_;
    NameBuffers name_buffers_{0};
    std::vector<PlacedLabel> placed_labels_ = std::vector<PlacedLabel>(kMaxMapNames);
    // The country names of the previous drag frame, placed first in the next one (#346).
    std::array<std::size_t, kMaxPlacedLabels> kept_countries_{};
    ReleasedDragNames released_names_;
    // Cadence experiment (#346): the camera the placed labels sit under, whether they were chosen
    // during a held drag, drag frames since that choice, and whether the last call reattached.
    Camera label_camera_{};
    bool placement_in_drag_ = false;
    bool reattached_ = false;
    std::size_t drag_frames_since_selection_ = 0;
    std::size_t last_label_count_ = 0;
    std::size_t last_city_count_ = 0;
    // The labels placed for the current view (#256): counts into placed_labels_ and their key.
    LabelPlacement placement_;
    std::size_t label_placements_ = 0;
    // Timing title: slowest placement and total name drawing (placement included) since the last
    // refinement began, in microseconds.
    std::uint64_t max_place_us_ = 0, names_us_ = 0;
    std::optional<Places> places_;
    std::optional<PlaceScene> place_scene_;
    Overlays overlays_;
    Sidebar sidebar_;
    CardLines find_card_lines_{}; // lines of the Find result card shown in sidebar_ (#137, #393)
    AboutWindow about_;
    ScaleLabel scale_label_; // the scale's label in Monaco
    PrefsWindow prefs_window_;
    std::optional<FindPlacesWindow> find_; // points at countries_ and places_, declared above
    std::optional<Framebuffer> fb_;
    RefineRunner runner_; // the refinement job, the zoom preview and the markers
    std::uint64_t wake_ = 0;
    std::uint64_t copy_ms_ = 0;
    SettleTimer settle_; // the current refinement's settle time, taken once
    bool dirty_ = false, shown_quick_ = false;
    ShownFrame shown_; // overlays and the bar, built on a copy of the frame for each conversion
    bool bar_shown_ = false;
    unsigned terrain_refusals_ = 0; // refinements refused for a pack of the wrong size (#266)
    ClassicPresentation presentation_;
    unsigned present_bands_ = 0;
    bool foreground_ = true;
    ClassicMemoryRefusalNotice resize_notice_;
    std::uint64_t max_turn_ms_ = 0, max_step_ms_ = 0;
    std::size_t drag_label_frames_ = 0, drag_label_placements_ = 0;
    std::uint64_t drag_label_placement_us_ = 0, drag_label_draw_us_ = 0;
    std::uint64_t drag_frames_ = 0, drag_frame_total_us_ = 0, drag_frame_max_us_ = 0;
    bool redraw_ = true;
    CursorIntent cursor_ = CursorIntent::Arrow;
    CursorTarget hover_;
    ScreenPoint hover_at_{};
    std::uint64_t generation_seen_ = 0;
    bool hover_valid_ = false;
    bool help_shown_ = false;
};
} // namespace
int main() {
    InitGraf(&qd.thePort);
    InitFonts();
    InitWindows();
    InitMenus();
    if (const Handle bar = GetNewMBar(128)) {
        SetMenuBar(bar);
        AppendResMenu(GetMenuHandle(kAppleMenu), 'DRVR');
        DrawMenuBar();
    }
    TEInit();
    InitDialogs(nullptr);
    InitCursor();
    bool started = false;
    {
        Application app;
        started = app.init();
        if (started)
            app.run();
    } // the partly built application releases its memory before the alert needs some
    if (!started) {
        SysBeep(10);
        StopAlert(kStartupAlert, nullptr);
        return 1;
    }
    return 0;
}
