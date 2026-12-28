// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// Application state in the Elm style: a Model, the Msgs that can change it, and an update()
// that is a pure function of (Model, Msg). Time arrives inside messages and side effects are
// returned as data (Effects) for the platform layer to run, so any recorded sequence of
// messages replays to identical states.
//
// Holds no framebuffer, atlas or geometry: the view layer renders from a read-only Model.
#pragma once

#include "globe/find_text.hpp"
#include "globe/prefs.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <variant>

#include "globe/projection.hpp"
#include "globe/render.hpp"

namespace globe {

// Rendering quality plan (design doc section 4). Ticks advance Moving -> Settle -> Refine.
enum class QualityStage : std::uint8_t { Moving, Settle, Refine };

// How dragging turns the globe.
//  Turntable: the center's latitude and longitude change at a constant angle per pixel (scaled
//             by zoom), so north always stays up and every part of the window behaves alike.
//  Trackball: the point under the pointer follows it exactly; the globe can roll, and dragging
//             near the rim turns it faster.
enum class DragMode : std::uint8_t { Turntable, Trackball };

enum class Command : std::uint8_t {
    Left,
    Right,
    Up,
    Down,
    ZoomIn,
    ZoomOut,
    Reset,
    ToggleGraticule,
    ToggleBorders,
    AlignNorth,     // rotate about the view axis so north is up; the center stays put
    ToggleDragMode, // switch between Turntable and Trackball
    Quit,
    CycleStyle,
};

// What the user last picked on the globe, as today's atlas row indices (GPOL country, GPLC place).
// Plain data: card text and picking stay in the platform layer; only the result enters the Model.
struct Selection {
    enum class Kind : std::uint8_t { Nothing, Country, Place };
    Kind kind = Kind::Nothing;
    std::uint32_t index = 0; // row index of `kind`; 0 for Nothing (X11 defines None as a macro)
    bool operator==(const Selection&) const = default;
};
// The country highlighted over the map. A selected place gets a pointer instead (overlays.hpp) and
// does not count.
constexpr std::optional<std::uint32_t> focused_country(const Selection& selection) {
    if (selection.kind == Selection::Kind::Country)
        return selection.index;
    return std::nullopt;
}

// What the reader asked to see over the globe. Intent only: whether names can be drawn (a font, a
// pack) and where the sun is are facts the front end supplies when it draws.
struct View {
    bool night = false;
    bool measuring = false; // clicks place points instead of picking
    bool country_names = true, city_names = true;
    std::optional<LatLon> measure_a, measure_b; // the measured points, first to last
};
enum class Shown : std::uint8_t {
    Night,
    Measure,
    CountryNames,
    CityNames,
    Find,        // the search: a window, a dialog or a field, as the front end likes
    Information, // the pane with the card
    Controls     // the list of keys, over the card in Information; asking for it opens the pane
};

// The search the reader has open, or can come back to. What they asked for, not what was found:
// the results are derived from the text, the filter and the installed catalogs (FindList), and the
// field, the list and the keyboard focus are the front end's.
struct FindSession {
    bool open = false; // closing keeps the rest, so opening again shows the same search
    FindFilter filter = FindFilter::All;
    FindText text;
    // The result the reader moved to, by identity, not by row. Nothing: the best match, whichever
    // it is. It is a candidate; the place the atlas is about is Model::selection.
    Selection highlighted;
    // Counts the changes of `text` and `filter`, so that it names one set of results.
    std::uint32_t revision = 0;
};

// The Information pane. The text of its card is derived (Overlays::information_card).
enum class InfoSubject : std::uint8_t { Selected, Distance };
struct Information {
    // The layout the reader asked for, and the one the front end has carried out. They differ from
    // SetShown until InformationSettled. The globe's size is a third fact: it changes with Resize.
    bool open = true;
    bool shown = true;
    // Counts the changes of `open` the reader asked for, so that it names one request.
    std::uint32_t request = 0;
    // The list of keys lies over the card. Putting it away shows the card again, whatever the card
    // is about. It is never up while the pane is not wanted.
    bool controls = false;
    InfoSubject subject = InfoSubject::Selected; // Selected with no selection says so
    // The measurement a Distance card is about. Its own copy: the card stays when the points are
    // taken off the globe, or when the next measurement is started.
    LatLon from{}, to{};
};

// The city pointed at on the map.
constexpr std::optional<std::uint32_t> selected_place(const Selection& selection) {
    if (selection.kind == Selection::Kind::Place)
        return selection.index;
    return std::nullopt;
}

constexpr unsigned kElevationLevels = 4;
struct ElevationLevel {
    std::uint32_t width = 0, height = 0;
};
struct Model {
    std::array<ElevationLevel, kElevationLevels> elevations{};
    unsigned refine_level = 0, refine_target = 0;
    bool refine_active = false, refine_first = true;
    TerrainStyle terrain_style = TerrainStyle::Map;
    Preferences prefs;   // units; changed by SetPreferences, never redraws the globe
    View view;           // set by SetShown, and by clicks while measuring
    Selection selection; // set by PickResolved (no camera move) and FindChosen (which centres)
    FindSession find;
    Information information;
    Camera camera;
    Layers layers;
    DragMode drag_mode;
    QualityStage stage;
    std::uint64_t generation;     // invalidates obsolete in-flight screen-space work
    std::uint64_t stage_since_ms; // settle clock; separate from last user input for resize
    bool stage_needs_time;        // initial state or resize awaits its first timestamped message
    bool dragging;
    bool drag_active; // the pointer has moved past kDragSlopPx since the button went down
    bool drag_moved;  // the camera changed since the button went down
    ScreenPoint drag_last;
    bool click_valid; // a recent press that could become the first half of a double click
    ScreenPoint click_pos;
    std::uint64_t click_ms;
    std::uint64_t last_input_ms; // time of the most recent user input, from the message
    bool pick_pending; // a plain click waits kPickDelayMs for a second click before it picks
    ScreenPoint pick_pos;
    std::uint64_t pick_due_ms;
    // The view of the last completed refinement. A refinement that starts on the same view at
    // another zoom (so the cached frame can be scaled as a preview) skips the coarse levels: they
    // would only paint a rougher picture over it.
    Camera settled_camera{};
    TerrainStyle settled_style = TerrainStyle::Map;
    bool has_settled = false;
    std::uint32_t refine_start_width = 0; // grid width of the first level this refinement runs
};

// Messages. Coordinates are viewport pixels; time_ms is a monotonic clock supplied by the
// platform (or a trace), never read inside update().
struct PointerDown {
    std::uint64_t time_ms;
    double x;
    double y;
};
struct PointerMove {
    std::uint64_t time_ms;
    double x;
    double y;
};
struct PointerUp {
    std::uint64_t time_ms;
};
struct Wheel {
    std::uint64_t time_ms;
    int steps; // positive zooms in
};
struct CommandIssued {
    std::uint64_t time_ms;
    Command command;
};
struct SetPreferences {
    Preferences prefs;
};
// Show or stop showing one thing. Says the state, not "toggle", so a replay does not depend on how
// the recording program started. Leaving Measure forgets its points; closing Find or Information
// forgets nothing.
struct SetShown {
    Shown which;
    bool on;
};
struct Resize {
    int width;
    int height;
};
struct Repaint {};
struct Tick {
    std::uint64_t time_ms;
};

struct RegisterElevation {
    unsigned level;
    std::uint32_t width, height;
};

struct Refine {
    std::uint64_t generation;
    unsigned level;
};
struct RefinementFinished {
    std::uint64_t generation;
    unsigned level;
};

// The front end resolved a plain click (Effects::pick) against its picking data. Not sent while
// measuring or when the click was off the globe. Replaces the selection; nothing else changes.
struct PickResolved {
    Selection selection;
};

// A Find result was chosen (#393, first slice): select it and turn the globe north-up onto
// `anchor`, keeping the zoom. The front end resolves the anchor from its catalog (find_anchor), so
// no lookup happens in update(). Interim: there is no Back history. Draft ADR 0005 calls a camera
// move like this a navigation; when its history lands this becomes NavigateRequested, and Back
// covers Find too (docs/design/find-index.md). A non-finite or out-of-range anchor only selects.
struct FindChosen {
    std::uint64_t time_ms;
    Selection selection;
    LatLon anchor;
};

// The front end has tried to show or hide the Information pane, as `wanted` said. `request` is
// Information::request as it was when the front end began. `accepted`: it is done, and the pane is
// as wanted. Otherwise nothing changed on screen, and the request is withdrawn, unless the reader
// has made another one since.
struct InformationSettled {
    std::uint32_t request;
    bool wanted;
    bool accepted;
};
// The whole text of the Find field after an edit. The front end's own field does the editing, so
// the message says the result and not the keystroke. Ignored while Find is closed, as are the next
// two.
struct SetFindText {
    FindText text;
};
struct SetFindFilter {
    FindFilter filter;
};
// The reader moved to a result. `revision` is that of the results they were looking at: a highlight
// made on results that have been replaced since is ignored.
struct HighlightFound {
    std::uint32_t revision;
    Selection selection;
};
using Msg =
    std::variant<PointerDown, PointerMove, PointerUp, Wheel, CommandIssued, Resize, Repaint, Tick,
                 RegisterElevation, RefinementFinished, SetPreferences, PickResolved, FindChosen,
                 SetShown, SetFindText, SetFindFilter, HighlightFound, InformationSettled>;

struct Effects {
    // The view or the data changed: a job started before this message is obsolete. Stop it, and any
    // native submission still working from its frames, before acting on anything below. Set exactly
    // when the generation changed.
    bool cancel_refinement = false;
    std::optional<Refine> refine;
    // Render the view. Also set when a cancelled refinement leaves its refined frame of the old
    // generation on screen.
    bool redraw = false;
    // What is drawn over the globe changed: the selection (a country's highlight, a city's
    // pointer), the night side or the measured points. Compose and show the current frame again,
    // unless a redraw is owed: the working frame then still shows the old view, and the render
    // brings the highlight.
    bool recompose = false;
    // Which names are wanted changed. Apart from recompose because each front end draws names
    // itself.
    bool relabel = false;
    // A measurement was finished, or its units changed: show its card.
    bool measured = false;
    // The Find session changed, or was asked for again: bring its window or field up to date.
    // Results are searched again only if the text or filter changed (FindList::follow).
    bool find = false;
    // Show the card for the model again, and any control that says whether the pane is open. When
    // Information::open differs from Information::shown, also try to lay the window out as wanted
    // and answer with InformationSettled. None of this renders the globe. A globe that gets or
    // loses the pane's space is a Resize, sent only once the front end has the buffers for it.
    bool information = false;
    bool quit = false;
    // Request a wake (a Tick message) after this delay; 0 means no new request. A new request
    // replaces any earlier one that has not fired: platforms keep a single deadline (an X11 select
    // timeout, the sleep argument of WaitNextEvent), never one timer per request, because input
    // such as pointer motion asks for a wake on every message. A stale wake that does fire is
    // harmless: update checks the current stage and input timestamp.
    std::uint32_t wake_after_ms = 0;
    // Show the pixels already in the framebuffer again (window exposed, update event). Nothing
    // may be rendered or restarted for it: the model did not change. A platform with no valid
    // frame yet (the first expose, or after its buffers were recreated) renders instead.
    bool present_only = false;
    // A plain click was not followed by a second click in time: pick the country or place under
    // `pick_at` (view coordinates) and report it as PickResolved. This effect does not itself
    // change the model; nothing is rendered for it.
    bool pick = false;
    ScreenPoint pick_at{};
};

// Fresh state for a viewport: north up, centered on a fixed home position, globe sized to fit.
// Dimensions outside 1..kMaxViewportDimension are clamped.
Model initial_model(int width, int height);

// Smallest and largest allowed globe radius for a viewport.
double min_radius_px(int width, int height);
double max_radius_px(int width, int height);

// Layers to draw for the current state. The graticule is hidden while a drag is in progress to
// keep frames cheap; releasing the button redraws it.
Layers effective_layers(const Model& model);
RenderQuality quality_for(const Model& model);
// Deterministic start effect, also used by explicit headless refinement benchmarks.
Effects start_refinement(Model& model);

// One entry per Command, indexed by its enum value. All current commands are visible;
// checked describes stored layer preferences and whether Trackball mode is selected.
struct CommandState {
    bool visible = true;
    bool enabled = true;
    bool checked = false;
    bool operator==(const CommandState&) const = default;
};
constexpr std::size_t kCommandCount = static_cast<std::size_t>(Command::CycleStyle) + 1;
using ToolbarState = std::array<CommandState, kCommandCount>;
ToolbarState toolbar_state(const Model& model);

enum class CursorIntent : std::uint8_t { Arrow, OpenHand, ClosedHand, PointingHand };
// What a click at the pointer would act on, reported by the front end from the picking data. Both
// flags are cheap to know: `selection` is whether a country is focused (see focused_country; a
// click on the sea then clears it, so the whole globe is clickable); `object` is whether a place is
// under the pointer.
struct CursorTarget {
    bool selection = false;
    bool object = false;
    bool operator==(const CursorTarget&) const = default;
};
// Closed hand while dragging; off the globe an arrow; on it a pointing hand where a click does
// something and the open hand where it only starts a drag.
CursorIntent cursor_for(const Model& model, ScreenPoint pointer, CursorTarget target = {});
struct ButtonRect {
    int x, y, width, height;
};
constexpr int kToolbarWidth = 404, kToolbarHeight = 132;
ButtonRect toolbar_button(Command command);
std::optional<Command> toolbar_hit(ScreenPoint pointer);

// Two presses within kDoubleClickMs and kDoubleClickSlopPx, the second on the globe, zoom in by
// kDoubleClickZoom and center the globe on the clicked point.
constexpr std::uint64_t kDoubleClickMs = 400;
// A plain click picks only after this long without a second click, so a double click zooms and
// does not also open a card. It must not be shorter than kDoubleClickMs.
constexpr std::uint64_t kPickDelayMs = kDoubleClickMs;
// Shortcut keys both front ends honor, by the character typed (any case). Arrow, Page and function
// keys are decoded by each front end; this is the part that must not drift between them. Escape
// is character 27. The table behind it is the one in globe/controls.hpp, which also feeds Help.
struct KeyBinding {
    enum class Overlay : std::uint8_t { Nothing, Night, Measure, Help };
    std::optional<Command> command;     // sent through update()
    Overlay overlay = Overlay::Nothing; // an overlay or window the front end handles itself
};
KeyBinding binding_for_char(int ch);
// Overall refinement progress 0..1 given the running job's own fraction: the elevation levels run
// one job each, coarse to fine, so each level is an equal share. 1 when nothing is refining.
double refine_progress(const Model& model, double job_fraction);
constexpr double kDoubleClickSlopPx = 6.0;
constexpr double kDoubleClickZoom = 2.0;

// A press alone changes nothing: no stage change, no new generation, no redraw. A drag begins once
// the pointer is more than kDragSlopPx from where the button went down; the globe then follows the
// pointer from that press position, so nothing lags. A release without a drag leaves the model
// visibly untouched, and platforms treat it as a click (country picking).
constexpr double kDragSlopPx = 3.0;

constexpr std::uint32_t kSettleDelayMs = 150;
// While a drag is active (button down, past the slop) platforms keep showing the plain moving
// frame: a refinement started by a pause computes into the framebuffer but is not presented until
// release.
constexpr bool presentation_held(const Model& model) {
    return model.dragging && model.drag_active;
}
// A drag that pauses this long (button still down) starts refining; moving again cancels it, and
// releasing after it finished keeps the result, shown at once.
constexpr std::uint32_t kDragPauseMs = 300;
constexpr std::uint32_t kRefineDelayMs = 1; // separate event-loop turn for Settle work

Effects update(Model& model, const Msg& msg);

} // namespace globe
