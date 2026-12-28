// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// The interaction lifecycle over generated message sequences (#256): press, drag, pause, uncover,
// overlay, Find, resize and release in random order, with refinement finishing whenever it does.
//
// Production code under test: update(), RefineRunner, ShownFrame, Overlays, the retained-frame
// rules and ClassicPresentation. Simulated: the native surface (`image_` is the XImage or GWorld,
// `window_` the screen), the event loop and the clock. `Sim` follows the order of work in the two
// adapters' apply() and event loops but is not their code; test_x11_lifecycle drives the real X11
// adapter through the same kinds of step, and Classic needs its own evidence.
//
// After every step the rules below must hold, and after the last one the window must show exactly
// what a program that had only ever rendered the final view would show. Each rule has a control: a
// deliberately wrong adapter that some generated sequence must expose.
//
//   test_lifecycle [REPO_ROOT [BUILD_DIR [FIRST_SEED COUNT]]]
//
// A failure prints its seed and steps. Given a seed, the controls are left out.
#include "atlas_util.hpp"
#include "check.hpp"
#include "classic_present.hpp"
#include "globe/app.hpp"
#include "globe/countries.hpp"
#include "globe/elevation.hpp"
#include "globe/find.hpp"
#include "globe/overlays.hpp"
#include "globe/refine_runner.hpp"
#include "globe/shown_frame.hpp"
#include "globe/terrain.hpp"
#include "globe/trace.hpp"
#include "retained_frame.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>
using namespace globe;
using atlas_util::Bytes;
// Buffers and scenes are created once, checked where they are made and then used throughout.
// NOLINTBEGIN(bugprone-unchecked-optional-access)
namespace {
using Pixels = std::vector<Rgb565>;
constexpr std::int64_t kWallClock = 1766600000; // fixed, so the night side does not move

Bytes read_file(const std::string& path) {
    Bytes b;
    if (std::FILE* f = std::fopen(path.c_str(), "rb")) {
        for (int c; (c = std::fgetc(f)) != EOF;)
            b.push_back(static_cast<std::uint8_t>(c));
        std::fclose(f);
    }
    return b;
}
// The header of the real pack over a small grid whose neighbouring cells contrast.
Bytes small_grid(Bytes bytes, unsigned width) {
    const unsigned height = width / 2;
    bytes.resize(552 + static_cast<std::size_t>(width) * height);
    store_le32(bytes.data() + 8, width);
    store_le32(bytes.data() + 12, height);
    for (std::size_t i = 552; i < bytes.size(); ++i)
        bytes[i] = static_cast<std::uint8_t>((i * 73) % 256);
    store_le32(bytes.data() + 36,
               crc32_extend(crc32(bytes.data(), 36), bytes.data() + 40, bytes.size() - 40));
    return bytes;
}
struct World {
    Bytes atlas_bytes, country_bytes, place_bytes, grid_bytes[2];
    std::optional<Scene> scene;
    std::optional<Countries> countries;
    std::optional<CountryScene> country_scene;
    std::optional<Places> places;
    std::optional<PlaceScene> place_scene;
    std::optional<TerrainScene> grids[2];
    bool load(const std::string& root) {
        atlas_bytes = atlas_util::make_atlas(
            {{1, {{20000, 20000}, {26000, 24000}, {32000, 20000}}}}, "lifecycle");
        country_bytes = read_file(root + "/data/countries.gpol");
        const auto header = read_file(root + "/data/elevation-1deg.gelv");
        const auto atlas = Atlas::parse(atlas_bytes.data(), atlas_bytes.size());
        countries = Countries::parse(country_bytes.data(), country_bytes.size());
        place_bytes = read_file(root + "/data/cities.gplc");
        places = Places::parse(place_bytes.data(), place_bytes.size());
        CHECK(atlas && countries && places && header.size() >= 552);
        if (!atlas || !countries || !places || header.size() < 552)
            return false;
        scene = Scene::create(*atlas);
        country_scene = CountryScene::create(*countries);
        place_scene = PlaceScene::create(*places);
        for (unsigned i = 0; i < 2; ++i) {
            grid_bytes[i] = small_grid(header, i == 0 ? 36 : 72);
            const auto grid = Elevation::parse(grid_bytes[i].data(), grid_bytes[i].size());
            CHECK(grid.has_value());
            if (!grid)
                return false;
            grids[i] = TerrainScene::create(*grid);
        }
        return scene && country_scene && place_scene && grids[0] && grids[1];
    }
};

enum class Frontend : std::uint8_t {
    Whole, // as X11: convert and submit in one call, refinement frames throttled
    Sliced // as Classic: capture on one turn, submit rows on later ones, stop in the background
};
// A deliberately wrong adapter, one per rule.
enum class Fault : std::uint8_t {
    None,
    KeepJob,             // a new generation does not cancel the running job
    HeldConvert,         // an uncover during a hold converts the working frame
    DropRelease,         // release does not publish the work the hold withheld
    ReshowBeforeRender,  // a new highlight is shown before the render its new view owes
    LoseWake,            // a requested wake is dropped
    ForgetDeferred,      // an overlay changed during a hold is not marked as withheld
    ResizeKeepsApproval, // a new surface keeps the old one's approval
    InterfaceReshows,    // a change of Find or Information shows the frame again (#114)
    CityMarkStale,       // only a changed country is shown, not a changed city (#394)
};
constexpr const char* kFaultNames[] = {"none",
                                       "keep job",
                                       "held convert",
                                       "drop release",
                                       "early reshow",
                                       "lose wake",
                                       "forget deferred",
                                       "resize keeps approval",
                                       "interface reshows",
                                       "city mark stale"};

struct Rng {
    std::uint32_t state;
    std::uint32_t next() {
        state = state * 1664525U + 1013904223U;
        return state >> 8;
    }
    unsigned below(unsigned n) { return next() % n; }
    double real(double low, double high) { return low + (high - low) * (next() / 16777216.0); }
};

bool same_point(const std::optional<LatLon>& a, const std::optional<LatLon>& b) {
    return a.has_value() == b.has_value() &&
           (!a || (a->lat_deg == b->lat_deg && a->lon_deg == b->lon_deg));
}
// Messages about Find and Information alone. No frame, job or wake may follow from them.
bool interface_only(const Msg& msg) {
    if (const auto* s = std::get_if<SetShown>(&msg))
        return s->which == Shown::Find || s->which == Shown::Information ||
               s->which == Shown::Controls;
    return std::holds_alternative<SetFindText>(msg) || std::holds_alternative<SetFindFilter>(msg) ||
           std::holds_alternative<HighlightFound>(msg);
}
class Sim {
  public:
    Sim(World& world, Frontend frontend, unsigned levels, Fault fault)
        : world_(world), frontend_(frontend), levels_(levels), fault_(fault), runner_(*world.scene),
          fb_(Framebuffer::create(kWidth, kHeight)) {
        for (unsigned i = 0; i < levels; ++i)
            update(model_, RegisterElevation{i, world.grids[i]->grid().width(),
                                             world.grids[i]->grid().height()});
        overlays_.attach(&*world.countries, &*world.country_scene, &*world.places,
                         &*world.place_scene);
        image_.assign(area(), 0);
        window_ = image_;
        send(Tick{now_});
        render_owed();
    }
    const char* broken() const { return broken_; }
    const Model& model() const { return model_; }
    std::uint64_t now() const { return now_; }
    void pass(std::uint64_t ms) { now_ += ms; }

    // What apply() does around update(), in the adapters' order.
    void send(const Msg& msg) {
        const auto generation = model_.generation;
        const auto stage = model_.stage;
        const bool was_held = presentation_held(model_);
        const Selection selection = model_.selection;
        const View view = model_.view;
        const bool interface_message = interface_only(msg);
        const Pixels image_before = interface_message ? image_ : Pixels{};
        const auto frame_state = [&] {
            return std::tuple{approved_, ahead_, redraw_, wake_, runner_.active()};
        };
        const auto frame_before = frame_state();
        if (!std::holds_alternative<SetPreferences>(msg))
            sent_.push_back(msg); // a preference has no trace form
        const Effects fx = update(model_, msg);
        // What each adapter used to work out for itself by comparing the model before and after.
        const bool cancelled = model_.generation != generation;
        expect(fx.cancel_refinement == cancelled, "cancel differs from the generation change");
        expect(fx.redraw || !cancelled || stage != QualityStage::Refine,
               "a cancelled refined frame is not replaced");
        const bool relabelled = view.country_names != model_.view.country_names ||
                                view.city_names != model_.view.city_names;
        expect(fx.recompose == (model_.selection != selection || view.night != model_.view.night ||
                                view.measuring != model_.view.measuring ||
                                !same_point(view.measure_a, model_.view.measure_a) ||
                                !same_point(view.measure_b, model_.view.measure_b)),
               "recompose differs from what is drawn over the globe");
        expect(fx.relabel == relabelled, "relabel differs from the names wanted");
        if (fx.recompose && fault_ == Fault::ReshowBeforeRender)
            reshow();
        if (fx.cancel_refinement && fault_ != Fault::KeepJob) {
            classic_.cancel();
            runner_.cancel(&*fb_, model_.camera);
        }
        if (fx.refine) {
            if (!presentation_held(model_))
                ahead_ = false;
            expect(runner_.start(model_, &*fb_, terrain()), "a job was refused");
        }
        redraw_ |= fx.redraw;
        const bool ignored = fault_ == Fault::CityMarkStale && selection != model_.selection &&
                             focused_country(selection) == focused_country(model_.selection);
        if ((fx.recompose && !ignored && fault_ != Fault::ReshowBeforeRender) || fx.relabel)
            reshow();
        if (std::holds_alternative<PointerUp>(msg) && fault_ != Fault::DropRelease &&
            retained_publish_on_release(was_held, model_.stage == QualityStage::Moving, ahead_,
                                        redraw_, can_present()))
            publish();
        expect(!(fx.redraw && model_.stage_needs_time) || std::holds_alternative<Resize>(msg),
               "only a resize or a registration waits for the clock");
        if (fx.redraw && model_.stage_needs_time)
            send(Tick{now_}); // starts the settle clock; it asks for the wake
        else if (fx.wake_after_ms != 0 && fault_ != Fault::LoseWake)
            wake_ = now_ + fx.wake_after_ms;
        if (fx.pick) {
            const auto click = overlays_.click(model_.camera, fx.pick_at, model_.selection);
            if (click)
                send(PickResolved{*click});
        }
        if (fault_ == Fault::InterfaceReshows && (fx.find || fx.information) && rendered_)
            convert_and_show();
        expect(!interface_message || (frame_state() == frame_before && image_ == image_before &&
                                      model_.generation == generation && model_.stage == stage),
               "an interface message touched the frame");
        if (!was_held && presentation_held(model_))
            held_image_ = image_;
    }
    void set_units(Units units) {
        send(SetPreferences{{units}});
        reshow(); // the scale follows the units
    }
    // Something covered the window and went away: its pixels are gone until the program repaints.
    void uncover() {
        window_.assign(area(), kBackground);
        if (frontend_ == Frontend::Whole && redraw_)
            return;
        const bool held = presentation_held(model_) && fault_ != Fault::HeldConvert;
        const bool may_convert = can_present() && !classic_.pending(model_.generation);
        switch (retained_repaint(held, may_convert, approved_)) {
        case RetainedRepaint::Convert:
            convert_and_show();
            break;
        case RetainedRepaint::Replay:
            window_ = image_;
            break;
        case RetainedRepaint::LeaveBackground:
            break;
        }
    }
    void resize(int width, int height, bool out_of_memory) {
        if (out_of_memory || (width == model_.camera.width && height == model_.camera.height))
            return; // refused: nothing the model or the job can see has happened
        auto fb = Framebuffer::create(width, height);
        runner_.cancel(nullptr, model_.camera);
        classic_.cancel();
        fb_.emplace(std::move(*fb));
        rendered_.reset();
        if (fault_ != Fault::ResizeKeepsApproval)
            approved_ = false;
        image_.assign(area(), kUnwritten); // a new surface holds whatever was in memory
        window_.assign(area(), kBackground);
        if (presentation_held(model_))
            held_image_ = image_;
        send(Resize{width, height});
    }
    void foreground(bool on) {
        if (frontend_ != Frontend::Sliced || on == foreground_)
            return;
        foreground_ = on;
        if (!on)
            send(PointerUp{now_});
        else {
            ahead_ = true;
            if (!redraw_ && !presentation_held(model_))
                classic_.request(model_.generation);
        }
    }
    // One event-loop turn without input.
    void turn(Rng& rng) {
        if (foreground_ && wake_ != 0 && now_ >= wake_) {
            wake_ = 0;
            send(Tick{now_});
        }
        render_owed();
        if (frontend_ == Frontend::Sliced)
            submit_slice();
        for (unsigned steps = 1 + rng.below(4); can_step() && steps != 0; --steps)
            refine(1U + rng.below(6000), rng.below(3) == 0);
    }
    // Lets everything owed finish, then compares the window with a program that never did
    // anything but draw this view.
    void settle(Rng& rng) {
        foreground(true);
        if (model_.dragging)
            send(PointerUp{now_});
        for (unsigned turns = 0; !idle(); ++turns) {
            if (turns == 3000) {
                expect(false, "the program never settled");
                return;
            }
            if (!runner_.active() && !redraw_ && !classic_.pending(model_.generation) &&
                now_ < wake_)
                now_ = wake_; // asleep: nothing happens before the wake
            turn(rng);
            check();
        }
        expect(model_.stage == QualityStage::Refine && !model_.refine_active,
               "idle in an unfinished stage");
        expect(!ahead_, "idle with withheld work");
        expect(window_ == reference(), "the settled window is not the settled view");
    }
    // The rules that hold after every step.
    void check() {
        expect(!runner_.active() || runner_.job()->generation() == model_.generation,
               "a job outlived its generation");
        expect(!model_.refine_active || runner_.active(), "the model waits for a job that stopped");
        expect(model_.stage == QualityStage::Refine || wake_ != 0, "asleep before refining");
        expect(!model_.pick_pending || wake_ != 0, "asleep with a click waiting");
        if (presentation_held(model_))
            expect(image_ == held_image_, "the approved image changed during a hold");
        else if (foreground_ && !redraw_ && !classic_.pending(model_.generation)) {
            expect(!deferred_, "an overlay changed during a hold is still missing after it");
            expect(!ahead_ || runner_.active() || wake_ != 0, "finished work was never shown");
        }
        if (approved_)
            expect(image_ != Pixels(area(), kUnwritten), "a blank surface counts as approved");
    }

  private:
    static constexpr int kWidth = 64, kHeight = 48;
    static constexpr Rgb565 kBackground = 0x1234, kUnwritten = 0x4321;
    std::size_t area() const {
        return static_cast<std::size_t>(fb_->width()) * static_cast<std::size_t>(fb_->height());
    }
    void expect(bool ok, const char* rule) {
        if (!ok && broken_ == nullptr)
            broken_ = rule;
    }
    TerrainScene* terrain() {
        const auto level = quality_for(model_).elevation_level;
        return level < levels_ ? &*world_.grids[level] : nullptr;
    }
    bool can_present() const { return foreground_ && rendered_.has_value(); }
    bool can_step() const { return foreground_ && runner_.active(); }
    bool idle() const {
        return wake_ == 0 && !runner_.active() && !redraw_ && !classic_.pending(model_.generation);
    }
    void render_owed() {
        if (!foreground_ || !redraw_)
            return;
        runner_.render_moving(*fb_, model_, terrain());
        rendered_ = {model_.camera, model_.terrain_style};
        redraw_ = false;
        convert_and_show();
        if (presentation_held(model_))
            held_image_ = image_; // a moving frame is approved during a hold
    }
    void reshow() {
        switch (retained_reshow(presentation_held(model_),
                                redraw_ && fault_ != Fault::ReshowBeforeRender)) {
        case RetainedReshow::Defer:
            ahead_ = ahead_ || fault_ != Fault::ForgetDeferred;
            deferred_ = true;
            break;
        case RetainedReshow::AwaitRedraw:
            break;
        case RetainedReshow::Convert:
            if (rendered_)
                convert_and_show();
            break;
        }
    }
    void publish() {
        if (frontend_ == Frontend::Sliced)
            classic_.request(model_.generation);
        else
            convert_and_show();
    }
    // The working frame into the native image, composed as both adapters compose it.
    void convert() {
        expect(rendered_ && rendered_->style == model_.terrain_style &&
                   same_orientation(rendered_->camera, model_.camera) &&
                   rendered_->camera.radius_px == model_.camera.radius_px,
               "a frame was shown under a view it does not have");
        const auto& shown = shown_.begin(
            overlays_, *fb_, model_.camera, kWallClock, frame_settled(model_, runner_.unfinished()),
            bar_progress(model_, runner_.job()), model_.selection, model_.view);
        image_.assign(shown.data(), shown.data() + area());
        shown_.end();
        approved_ = true;
        ahead_ = deferred_ = false;
    }
    void convert_and_show() {
        classic_.cancel();
        convert();
        window_ = image_;
    }
    void submit_slice() {
        const auto generation = model_.generation;
        if (presentation_held(model_) || !foreground_)
            return;
        if (classic_.needs_capture(generation)) {
            convert();
            classic_.begin(generation, fb_->height());
        } else if (classic_.active(generation)) {
            const auto width = static_cast<std::size_t>(fb_->width());
            for (int y = classic_.first(); y < classic_.end(); ++y)
                std::memcpy(&window_[static_cast<std::size_t>(y) * width],
                            &image_[static_cast<std::size_t>(y) * width], width * sizeof(Rgb565));
            classic_.submitted(generation);
        }
    }
    void refine(unsigned budget, bool throttled) {
        const auto step = runner_.step(*fb_, model_, budget);
        if (step.band_ready) {
            if (presentation_held(model_) || (frontend_ == Frontend::Whole && throttled))
                ahead_ = true;
            else if (frontend_ == Frontend::Sliced) {
                ahead_ = true;
                classic_.request(model_.generation);
            } else
                convert_and_show();
        }
        const auto outcome = runner_.take_outcome();
        if (!outcome || !outcome->finished())
            return; // cancelled: its frame is unfinished and it reports nothing
        // X11 publishes the last frame before reporting it, Classic after.
        const auto flush = [&] {
            if ((ahead_ || shown_.quick() || shown_.bar()) && !presentation_held(model_))
                publish();
        };
        if (frontend_ == Frontend::Whole)
            flush();
        send(RefinementFinished{outcome->generation, outcome->level});
        if (frontend_ == Frontend::Sliced && !runner_.active())
            flush();
        finished_ = {outcome->generation, outcome->level};
    }
    Pixels reference() const {
        Model model = model_;
        model.refine_active = false;
        model.has_settled = false;
        RefineRunner runner(*world_.scene);
        auto fb = Framebuffer::create(model.camera.width, model.camera.height);
        fb->clear(kUnwritten);
        for (auto fx = start_refinement(model); fx.refine;) {
            const auto level = quality_for(model).elevation_level;
            runner.start(model, &*fb, level < levels_ ? &*world_.grids[level] : nullptr);
            while (runner.active())
                runner.step(*fb, model, 1U << 20U);
            fx = update(model, RefinementFinished{model.generation, model.refine_level});
        }
        Overlays overlays;
        overlays.attach(&*world_.countries, &*world_.country_scene, &*world_.places,
                        &*world_.place_scene);
        ShownFrame shown;
        const auto& frame = shown.begin(overlays, *fb, model.camera, kWallClock, true, -1.0,
                                        model.selection, model.view);
        Pixels out(frame.data(), frame.data() + area());
        shown.end();
        return out;
    }

  public:
    // A completion for a job that is not the current one: stale, duplicate or for another level.
    void late_completion(Rng& rng) {
        const Model before = model_;
        RefinementFinished late = finished_;
        if (rng.below(2) == 0)
            late = {model_.generation, model_.refine_level + 1};
        else if (late.generation == model_.generation && model_.refine_active)
            return; // it could be the running job's own
        const Effects fx = update(model_, late);
        expect(!fx.refine && !fx.redraw && fx.wake_after_ms == 0 &&
                   before.refine_active == model_.refine_active &&
                   before.refine_level == model_.refine_level && before.stage == model_.stage &&
                   before.has_settled == model_.has_settled,
               "a late completion changed the model");
    }

    // The recorded messages, written out and read back, must rebuild what the reader asked to see.
    // Units are not in a trace, so they are left out.
    bool replays() const {
        Model model = initial_model(kWidth, kHeight);
        for (unsigned i = 0; i < levels_; ++i)
            update(model, RegisterElevation{i, world_.grids[i]->grid().width(),
                                            world_.grids[i]->grid().height()});
        for (const auto& msg : sent_) {
            char line[kTraceMaxLine + 1];
            const auto length = format_message(msg, line, sizeof line);
            const auto back = parse_message({line, length});
            if (!back)
                return false;
            update(model, *back);
        }
        const View &a = model.view, &b = model_.view;
        return model.generation == model_.generation && model.selection == model_.selection &&
               a.night == b.night && a.measuring == b.measuring &&
               a.country_names == b.country_names && a.city_names == b.city_names &&
               same_point(a.measure_a, b.measure_a) && same_point(a.measure_b, b.measure_b) &&
               model.find.open == model_.find.open && model.find.text == model_.find.text &&
               model.find.filter == model_.find.filter &&
               model.find.highlighted == model_.find.highlighted &&
               model.find.revision == model_.find.revision &&
               model.information.open == model_.information.open &&
               model.information.shown == model_.information.shown &&
               model.information.controls == model_.information.controls &&
               model.information.subject == model_.information.subject;
    }

  private:
    struct RenderedView {
        Camera camera;
        TerrainStyle style;
    };
    World& world_;
    Frontend frontend_;
    unsigned levels_;
    Fault fault_;
    const char* broken_ = nullptr;
    std::vector<Msg> sent_;
    Model model_ = initial_model(kWidth, kHeight);
    RefineRunner runner_;
    std::optional<Framebuffer> fb_;
    Overlays overlays_;
    ShownFrame shown_;
    ClassicPresentation classic_; // stays idle on the Whole front end
    Pixels image_, window_, held_image_;
    std::optional<RenderedView> rendered_; // the view the working frame was drawn for
    RefinementFinished finished_{~0ULL, 0};
    std::uint64_t now_ = 1000, wake_ = 0;
    bool approved_ = false; // image_ holds a complete converted frame of this surface
    bool ahead_ = false;    // the working frame or an overlay setting is newer than image_
    bool deferred_ = false; // for the rules only: an overlay changed during this hold
    bool redraw_ = true, foreground_ = true;
};

struct Step {
    enum class Kind : std::uint8_t {
        Turn,
        Message,
        Uncover,
        Resize,
        RefusedResize,
        Late,
        Background,
        Foreground,
        Units
    } kind = Kind::Turn;
    std::uint64_t wait = 0;
    std::optional<Msg> msg; // its time is stamped when it is sent
    int width = 0, height = 0;
};
constexpr Shown kShown[] = {Shown::Night,   Shown::Night,        Shown::Night,
                            Shown::Measure, Shown::CountryNames, Shown::CityNames,
                            Shown::Find,    Shown::Information,  Shown::Controls};
Step random_step(Rng& rng, bool pressed) {
    using K = Step::Kind;
    Step s;
    s.wait = rng.below(4) == 0 ? rng.below(500) : rng.below(30);
    const double x = rng.real(0, 64), y = rng.real(0, 48);
    const unsigned pick = rng.below(100);
    if (pick < 34)
        return s;
    s.kind = K::Message;
    if (pick < 40) {
        constexpr const char* kTexts[] = {"", "p", "pe", "peru"};
        if (pick < 38)
            s.msg = SetFindText{FindText(kTexts[rng.below(4)])};
        else if (pick < 39)
            s.msg = SetFindFilter{static_cast<FindFilter>(rng.below(3))};
        else
            s.msg = HighlightFound{rng.below(4), {Selection::Kind::Country, rng.below(170)}};
        return s;
    }
    if (pick < 50)
        s.msg = pressed ? Msg{PointerUp{0}} : Msg{PointerDown{0, x, y}};
    else if (pick < 66)
        s.msg = PointerMove{0, x, rng.below(4) == 0 ? rng.real(-400, 400) : y};
    else if (pick < 70)
        s.msg = Wheel{0, static_cast<int>(rng.below(9)) - 4};
    else if (pick < 75) {
        const auto command = static_cast<Command>(rng.below(kCommandCount));
        s.msg = CommandIssued{0, command == Command::Quit ? Command::Reset : command};
    } else if (pick < 80)
        s.msg = FindChosen{0,
                           {static_cast<Selection::Kind>(1 + rng.below(2)), rng.below(170)},
                           {rng.below(5) == 0 ? 95.0 : rng.real(-90, 90), rng.real(-180, 180)}};
    else if (pick < 85)
        s.msg = SetShown{kShown[rng.below(std::size(kShown))], rng.below(2) == 0};
    else if (pick < 90)
        s.kind = K::Uncover;
    else if (pick < 94) {
        s.kind = rng.below(2) == 0 ? K::Resize : K::RefusedResize;
        s.width = 40 + static_cast<int>(rng.below(4)) * 8;
        s.height = 32 + static_cast<int>(rng.below(3)) * 8;
    } else if (pick < 96)
        s.kind = K::Late;
    else if (pick < 98)
        s.kind = rng.below(2) == 0 ? K::Background : K::Foreground;
    else
        s.kind = K::Units;
    return s;
}
template <std::size_t Index = 0> void stamp(Msg& msg, std::uint64_t now) {
    if constexpr (Index < std::variant_size_v<Msg>) {
        if (auto* m = std::get_if<Index>(&msg)) {
            if constexpr (requires { m->time_ms; })
                m->time_ms = now;
        } else
            stamp<Index + 1>(msg, now);
    }
}
void run_step(Sim& sim, const Step& step, Rng& rng) {
    using K = Step::Kind;
    sim.pass(step.wait);
    switch (step.kind) {
    case K::Turn:
        break;
    case K::Message: {
        Msg msg = *step.msg;
        stamp(msg, sim.now());
        sim.send(msg);
        break;
    }
    case K::Uncover:
        sim.uncover();
        break;
    case K::Resize:
    case K::RefusedResize:
        sim.resize(step.width, step.height, step.kind == K::RefusedResize);
        break;
    case K::Late:
        sim.late_completion(rng);
        break;
    case K::Background:
    case K::Foreground:
        sim.foreground(step.kind == K::Foreground);
        break;
    case K::Units:
        sim.set_units(sim.model().prefs.units == Units::Metric ? Units::Imperial : Units::Metric);
        break;
    }
    sim.check();
    sim.turn(rng); // the loop handles an event, then does its own work
    sim.check();
}
// The anchor scenario: turn, pause until refinement runs (or ends), uncover, release, with the odd
// unrelated step in between. Random steps alone seldom hold still long enough.
void paused_drag(Rng& rng, std::vector<Step>& steps) {
    using K = Step::Kind;
    const auto message = [&](const Msg& msg, std::uint64_t wait) {
        Step s;
        s.kind = K::Message;
        s.wait = wait;
        s.msg = msg;
        steps.push_back(s);
    };
    const double x = rng.real(10, 50), y = rng.real(10, 40);
    message(PointerDown{0, x, y}, rng.below(600));
    // Straight up or down reaches the latitude limit, where a drag cannot turn the globe further.
    const double reach = rng.below(3) == 0 ? (rng.below(2) == 0 ? -400 : 400) : 0;
    for (unsigned moves = 1 + rng.below(3); moves != 0; --moves)
        message(PointerMove{0, reach != 0 ? x : x + rng.real(-30, 30),
                            reach != 0 ? y + reach * moves : y + rng.real(-30, 30)},
                1 + rng.below(30));
    for (unsigned turns = 4 + rng.below(30); turns != 0; --turns) {
        Step s;
        s.wait = 100;
        if (rng.below(6) == 0) {
            s.kind = rng.below(2) == 0 ? K::Uncover : K::Message;
            if (s.kind == K::Message)
                s.msg = SetShown{Shown::Night, rng.below(2) == 0};
        }
        steps.push_back(s);
        if (rng.below(40) == 0)
            steps.push_back(random_step(rng, true));
    }
    message(PointerUp{0}, rng.below(30));
}
struct Outcome {
    const char* broken = nullptr;
    std::size_t steps = 0;
};
std::vector<Step> generate(std::uint32_t seed) {
    Rng rng{seed * 2654435761U + 1};
    std::vector<Step> steps;
    bool pressed = false;
    for (unsigned n = 20 + rng.below(60); n != 0; --n) {
        if (!pressed && rng.below(12) == 0)
            paused_drag(rng, steps);
        steps.push_back(random_step(rng, pressed));
        if (steps.back().msg)
            pressed = std::holds_alternative<PointerDown>(*steps.back().msg) ||
                      (pressed && !std::holds_alternative<PointerUp>(*steps.back().msg));
    }
    return steps;
}
Outcome run(World& world, Frontend frontend, unsigned levels, Fault fault, std::uint32_t seed,
            const std::vector<Step>& steps) {
    Sim sim(world, frontend, levels, fault);
    Rng rng{seed ^ 0x5bd1e995U};
    Outcome out;
    for (const auto& step : steps) {
        run_step(sim, step, rng);
        ++out.steps;
        if ((out.broken = sim.broken()) != nullptr)
            return out;
    }
    sim.settle(rng);
    out.broken = sim.broken();
    if (out.broken == nullptr && !sim.replays())
        out.broken = "the recorded messages rebuild a different view";
    return out;
}
// Drops steps while the same rule still breaks, so a report is short enough to read.
std::vector<Step> shrink(World& world, Frontend frontend, unsigned levels, Fault fault,
                         std::uint32_t seed, std::vector<Step> steps, const char* rule) {
    for (std::size_t chunk = steps.size() / 2; chunk != 0; chunk /= 2)
        for (std::size_t at = 0; at + chunk <= steps.size();) {
            auto fewer = steps;
            fewer.erase(fewer.begin() + static_cast<std::ptrdiff_t>(at),
                        fewer.begin() + static_cast<std::ptrdiff_t>(at + chunk));
            const auto got = run(world, frontend, levels, fault, seed, fewer);
            if (got.broken != nullptr && std::strcmp(got.broken, rule) == 0)
                steps = std::move(fewer);
            else
                at += chunk;
        }
    return steps;
}
void print(const std::vector<Step>& steps) {
    constexpr const char* kNames[] = {"turn",    "message",        "uncover",
                                      "resize",  "refused resize", "late completion",
                                      "suspend", "resume",         "units"};
    for (const auto& s : steps) {
        char line[kTraceMaxLine + 1] = "";
        if (s.msg)
            format_message(*s.msg, line, sizeof line);
        else if (s.width != 0)
            std::snprintf(line, sizeof line, "%dx%d", s.width, s.height);
        std::printf("    +%llu ms  %s %s\n", static_cast<unsigned long long>(s.wait),
                    kNames[static_cast<unsigned>(s.kind)], line);
    }
}

struct Config {
    Frontend frontend;
    unsigned levels;
    const char* name;
};
constexpr Config kConfigs[] = {{Frontend::Whole, 0, "whole frames, no terrain"},
                               {Frontend::Whole, 1, "whole frames, one grid"},
                               {Frontend::Whole, 2, "whole frames, two grids"},
                               {Frontend::Sliced, 1, "sliced, one grid"}};

void test_generated(World& world, std::uint32_t first, std::uint32_t count) {
    for (std::uint32_t seed = first; seed != first + count; ++seed) {
        const auto steps = generate(seed);
        for (const auto& c : kConfigs) {
            const auto got = run(world, c.frontend, c.levels, Fault::None, seed, steps);
            CHECK(got.broken == nullptr);
            if (got.broken == nullptr)
                continue;
            std::printf("  seed %u, %s: %s\n", seed, c.name, got.broken);
            print(shrink(world, c.frontend, c.levels, Fault::None, seed, steps, got.broken));
            return;
        }
    }
}
// Both cities are in the view, so the frame shows a pointer before and another, or none, after. The
// view has finished refining by then: nothing else brings a new picture.
void test_selected_city(World& world) {
    using K = Step::Kind;
    constexpr Selection kFirst{Selection::Kind::Place, 0};
    const auto at = [&](Selection s) { return find_anchor(s, nullptr, &*world.places); };
    const Vec3 a = to_unit_vector(at(kFirst));
    // Another city some way off, but still well inside the disc.
    Selection other;
    for (std::uint32_t i = 1; i != world.places->count(); ++i) {
        const Selection s{Selection::Kind::Place, i};
        const Vec3 b = to_unit_vector(at(s));
        const double near = a.x * b.x + a.y * b.y + a.z * b.z;
        if (near > 0.7 && near < 0.95)
            other = s;
    }
    CHECK(other.kind == Selection::Kind::Place);
    for (const Selection next : {other, Selection{}}) {
        std::vector<Step> steps(62);
        for (auto& s : steps)
            s.wait = 200;
        steps.front().kind = steps.back().kind = K::Message;
        steps.front().msg = FindChosen{0, kFirst, at(kFirst)};
        steps.back().msg = PickResolved{next};
        for (const auto& c : kConfigs) {
            CHECK(run(world, c.frontend, c.levels, Fault::None, 1, steps).broken == nullptr);
            CHECK(run(world, c.frontend, c.levels, Fault::CityMarkStale, 1, steps).broken !=
                  nullptr);
        }
    }
}
// Every rule must be able to fail: each wrong adapter is caught by one of the same seeds.
void test_controls(World& world, std::uint32_t count) {
    for (unsigned f = 1; f < std::size(kFaultNames); ++f)
        for (const auto& c : {kConfigs[1], kConfigs[3]}) {
            const char* rule = nullptr;
            std::uint32_t seed = 0;
            for (; seed != count && rule == nullptr; ++seed)
                rule = run(world, c.frontend, c.levels, static_cast<Fault>(f), seed, generate(seed))
                           .broken;
            std::printf("control '%s', %s: %s after %u seeds\n", kFaultNames[f], c.name,
                        rule != nullptr ? rule : "never caught", seed);
            CHECK(rule != nullptr);
        }
}
} // namespace
// NOLINTEND(bugprone-unchecked-optional-access)

int main(int argc, char** argv) {
    World world;
    const bool loaded = world.load(argc > 1 ? argv[1] : ".");
    CHECK(loaded);
    if (!loaded)
        return TEST_MAIN_RESULT();
    const auto number = [&](int i, unsigned long fallback) {
        return static_cast<std::uint32_t>(argc > i ? std::strtoul(argv[i], nullptr, 10) : fallback);
    };
    test_selected_city(world);
    test_generated(world, number(3, 0), number(4, 300));
    if (argc <= 3)
        test_controls(world, 300);
    return TEST_MAIN_RESULT();
}
