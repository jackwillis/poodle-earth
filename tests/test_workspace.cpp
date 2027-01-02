// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// Find and Information as shared state (#114): open Find, type, move, choose, hide and reopen
// Information, clear. No window system: `Desk` is the smallest front end that acts on Effects.
//
// Production code under test: update(), the trace format, FindList over the installed catalogs and
// Overlays::information_card. Simulated: windows, layout and allocation.
//
// Two desks differ as two front ends may. One floats Find over the globe and closes it on a choice;
// the other has a field that stays. The same messages must leave the same semantic state on both.
//
// Rules hold after every message. Each has a control: a deliberately wrong transition that some
// session must expose.
//
//   test_workspace [REPO_ROOT [FIRST_SEED COUNT]]
#include "check.hpp"
#include "globe/app.hpp"
#include "globe/find.hpp"
#include "globe/overlays.hpp"
#include "globe/trace.hpp"

#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string>
#include <utility>
#include <vector>
using namespace globe;
// The catalogs are checked once, where they are loaded.
// NOLINTBEGIN(bugprone-unchecked-optional-access)
namespace {

std::vector<std::uint8_t> read_file(const std::string& path) {
    std::vector<std::uint8_t> b;
    if (std::FILE* f = std::fopen(path.c_str(), "rb")) {
        for (int c; (c = std::fgetc(f)) != EOF;)
            b.push_back(static_cast<std::uint8_t>(c));
        std::fclose(f);
    }
    return b;
}
struct World {
    std::vector<std::uint8_t> country_bytes, place_bytes;
    std::optional<Countries> countries;
    std::optional<Places> places;
    std::optional<CountryScene> country_scene;
    std::optional<PlaceScene> place_scene;
    bool load(const std::string& root) {
        country_bytes = read_file(root + "/data/countries.gpol");
        place_bytes = read_file(root + "/data/cities.gplc");
        countries = Countries::parse(country_bytes.data(), country_bytes.size());
        places = Places::parse(place_bytes.data(), place_bytes.size());
        if (!countries || !places)
            return false;
        country_scene = CountryScene::create(*countries);
        place_scene = PlaceScene::create(*places);
        return country_scene && place_scene;
    }
};

bool same_point(LatLon a, LatLon b) {
    return a.lat_deg == b.lat_deg && a.lon_deg == b.lon_deg;
}
bool same_point(const std::optional<LatLon>& a, const std::optional<LatLon>& b) {
    return a.has_value() == b.has_value() && (!a || same_point(*a, *b));
}
bool same_camera(const Camera& a, const Camera& b) {
    const auto same = [](Vec3 p, Vec3 q) { return p.x == q.x && p.y == q.y && p.z == q.z; };
    return a.width == b.width && a.height == b.height && a.radius_px == b.radius_px &&
           a.center_x == b.center_x && a.center_y == b.center_y && same(a.right, b.right) &&
           same(a.up, b.up) && same(a.forward, b.forward);
}
bool same_view(const View& a, const View& b) {
    return a.night == b.night && a.measuring == b.measuring && a.country_names == b.country_names &&
           a.city_names == b.city_names && same_point(a.measure_a, b.measure_a) &&
           same_point(a.measure_b, b.measure_b);
}
// Everything a picture of the globe or its refinement depends on, and the gesture in progress.
bool same_globe(const Model& a, const Model& b) {
    return same_camera(a.camera, b.camera) && a.generation == b.generation && a.stage == b.stage &&
           a.stage_since_ms == b.stage_since_ms && a.stage_needs_time == b.stage_needs_time &&
           a.refine_active == b.refine_active && a.refine_level == b.refine_level &&
           a.refine_target == b.refine_target && a.terrain_style == b.terrain_style &&
           a.layers.graticule == b.layers.graticule && a.layers.borders == b.layers.borders &&
           a.dragging == b.dragging && a.drag_active == b.drag_active &&
           a.drag_moved == b.drag_moved && a.pick_pending == b.pick_pending &&
           a.click_valid == b.click_valid && a.last_input_ms == b.last_input_ms &&
           a.selection == b.selection && same_view(a.view, b.view);
}
bool same_find(const FindSession& a, const FindSession& b) {
    return a.open == b.open && a.filter == b.filter && a.text == b.text &&
           a.highlighted == b.highlighted && a.revision == b.revision;
}
bool same_information(const Information& a, const Information& b) {
    return a.open == b.open && a.shown == b.shown && a.request == b.request &&
           a.controls == b.controls && a.subject == b.subject && same_point(a.from, b.from) &&
           same_point(a.to, b.to);
}
// What the reader would call the same session. It says nothing about pixels.
bool same_session(const Model& a, const Model& b) {
    return same_globe(a, b) && same_find(a.find, b.find) &&
           same_information(a.information, b.information);
}
// Messages that are about the interface alone.
bool interface_only(const Msg& msg) {
    if (const auto* s = std::get_if<SetShown>(&msg))
        return s->which == Shown::Find || s->which == Shown::Information ||
               s->which == Shown::Controls;
    return std::holds_alternative<SetFindText>(msg) || std::holds_alternative<SetFindFilter>(msg) ||
           std::holds_alternative<HighlightFound>(msg) ||
           std::holds_alternative<InformationSettled>(msg);
}
bool asks_for_globe_work(const Effects& fx) {
    return fx.cancel_refinement || fx.refine || fx.redraw || fx.recompose || fx.relabel ||
           fx.measured || fx.quit || fx.wake_after_ms != 0 || fx.present_only || fx.pick;
}

// Wrong transitions, one per rule.
enum class Fault : std::uint8_t {
    None,
    TypingRestarts,      // a keystroke in Find starts a new generation
    HidingRedraws,       // hiding Information renders the globe
    HidingResizes,       // hiding Information resizes the globe before there are buffers for it
    HidingClears,        // hiding Information clears the selection
    DismissForgets,      // closing Find forgets the search
    StaleHighlight,      // a highlight from replaced results is accepted
    HighlightKept,       // a new search keeps the old highlight
    HighlightChooses,    // moving the highlight already selects
    CardNotShown,        // a new selection does not ask for its card
    ChoiceReopens,       // choosing a result opens Information again
    DistanceForgotten,   // leaving Measure loses the distance on the card
    ClosedFindListens,   // an edit reaches a search that was dismissed
    RevisionStandsStill, // a new search does not say so
    HelpForgets,         // putting the controls away forgets what the card was about
    RefusalRecorded,     // a refused layout is recorded as done
    RefusalLingers       // a refused request is still wanted
};
constexpr const char* kFaultNames[] = {"none",
                                       "typing restarts refinement",
                                       "hiding redraws",
                                       "hiding resizes",
                                       "hiding clears",
                                       "dismissing forgets",
                                       "stale highlight",
                                       "highlight kept",
                                       "highlight chooses",
                                       "card not shown",
                                       "choice reopens",
                                       "distance forgotten",
                                       "closed Find listens",
                                       "revision stands still",
                                       "help forgets",
                                       "refusal recorded",
                                       "refusal lingers"};
Effects transition(Model& model, const Msg& msg, Fault fault) {
    const Model before = model;
    const auto* shown = std::get_if<SetShown>(&msg);
    const bool hides = shown != nullptr && shown->which == Shown::Information && !shown->on;
    const bool puts_help_away = shown != nullptr && shown->which == Shown::Controls && !shown->on;
    const auto* settled = std::get_if<InformationSettled>(&msg);
    const bool refused = settled != nullptr && !settled->accepted;
    const auto* highlight = std::get_if<HighlightFound>(&msg);
    if (fault == Fault::StaleHighlight && highlight != nullptr)
        return update(model, HighlightFound{model.find.revision, highlight->selection});
    if (fault == Fault::ClosedFindListens && std::holds_alternative<SetFindText>(msg)) {
        model.find.open = true;
        const Effects heard = update(model, msg);
        model.find.open = before.find.open;
        return heard;
    }
    Effects fx = update(model, msg);
    const bool searched = model.find.revision != before.find.revision;
    switch (fault) {
    case Fault::TypingRestarts:
        model.generation += searched ? 1U : 0U;
        break;
    case Fault::HidingRedraws:
        fx.redraw |= hides;
        break;
    case Fault::HidingResizes:
        if (hides)
            update(model, Resize{model.camera.width + 40, model.camera.height});
        break;
    case Fault::HidingClears:
        if (hides)
            model.selection = {};
        break;
    case Fault::DismissForgets:
        if (before.find.open && !model.find.open)
            model.find.text = {};
        break;
    case Fault::HighlightKept:
        if (searched)
            model.find.highlighted = before.find.highlighted;
        break;
    case Fault::HighlightChooses:
        if (highlight != nullptr)
            model.selection = model.find.highlighted;
        break;
    case Fault::CardNotShown:
        fx.information = fx.information && model.selection == before.selection;
        break;
    case Fault::ChoiceReopens:
        model.information.open |= std::holds_alternative<FindChosen>(msg);
        break;
    case Fault::DistanceForgotten:
        if (before.view.measuring && !model.view.measuring)
            model.information.from = model.information.to = {};
        break;
    case Fault::RevisionStandsStill:
        model.find.revision = before.find.revision;
        break;
    case Fault::HelpForgets:
        if (puts_help_away)
            model.information.subject = InfoSubject::Selected;
        break;
    case Fault::RefusalRecorded:
        if (refused)
            model.information.shown = model.information.open = settled->wanted;
        break;
    case Fault::RefusalLingers:
        if (refused)
            model.information.open = before.information.open;
        break;
    default:
        break;
    }
    return fx;
}

enum class Style : std::uint8_t { Floating, Inline };

class Desk {
  public:
    static constexpr int kWide = 320, kPane = 120, kHigh = 200;
    Desk(const World& world, Style style, Fault fault = Fault::None)
        : model(initial_model(kWide - kPane, kHigh)), fault_(fault), style_(style),
          storage_(find_capacity(&*world.countries, &*world.places)),
          list(&*world.countries, &*world.places, storage_) {
        overlays_.attach(&*world.countries, &*world.country_scene, &*world.places,
                         &*world.place_scene);
        show_card();
    }
    void send(const Msg& msg) {
        const Model before = model;
        sent.push_back(msg);
        if (const auto* s = std::get_if<InformationSettled>(&msg); s != nullptr && s->accepted)
            pane_shown = s->wanted; // also when another desk's session is repeated here
        const Effects fx = transition(model, msg, fault_);
        rules(before, msg, fx);
        if (fx.find)
            searches += list.follow(model.find) ? 1 : 0;
        if (fx.information) {
            show_card();
            ++cards;
        }
        renders += fx.redraw ? 1 : 0;
        if (fx.pick) // as an adapter does, inside the message that asked for it
            if (const auto picked = overlays_.pick(model.camera, fx.pick_at, model.selection))
                send(PickResolved{*picked});
        const auto card = overlays_.information_card(model, Frontend::X11);
        expect(card_text_of(card) == card_, "the card on screen is not the model's");
        rules_of_find();
    }
    // The layout is brought to what the model wants in a later turn. `memory`: whether buffers for
    // the new globe size can be had.
    void lay_out(bool memory) {
        const bool wanted = model.information.open;
        if (model.information.shown == wanted)
            return;
        refusals += memory ? 0 : 1;
        send(InformationSettled{model.information.request, wanted, memory});
        if (memory)
            send(Resize{wanted ? kWide - kPane : kWide, kHigh});
    }
    // What a reader does, turned into messages the way an adapter does it.
    void type(char c) {
        FindText text = model.find.text;
        text.append(c);
        send(SetFindText{text});
    }
    void erase() {
        FindText text = model.find.text;
        text.erase_last();
        send(SetFindText{text});
    }
    void write(std::string_view text) {
        for (const char c : text)
            type(c);
    }
    void move(int rows) {
        if (const auto msg = list.by_rows(rows))
            send(*msg);
    }
    bool choose() {
        const auto chosen = list.choose(now);
        if (!chosen)
            return false;
        send(*chosen);
        if (style_ == Style::Floating) // its window would cover the place
            send(SetShown{Shown::Find, false});
        return true;
    }
    // A click that waits out the double-click window. The view is chosen so that it is on the
    // globe.
    void click(double x, double y) {
        now += 1000;
        send(PointerDown{now, x, y});
        send(PointerUp{now += 10});
        send(Tick{now += kPickDelayMs});
    }
    const std::string& card() const { return card_; }
    std::string_view card_title() const {
        return std::string_view(card_).substr(0, card_.find('\n'));
    }

    Model model;

  private:
    Fault fault_;
    Style style_;
    std::vector<Selection> storage_;

  public:
    FindList list;
    std::vector<Msg> sent;
    std::uint64_t now = 1000;
    std::size_t searches = 0, cards = 0, renders = 0, refusals = 0;
    bool pane_shown = true;
    const char* broken = nullptr;

  private:
    void expect(bool ok, const char* rule) {
        if (!ok && broken == nullptr)
            broken = rule;
    }
    static std::string card_text_of(const InfoCard& card) {
        std::string text(card.title);
        for (unsigned i = 0; i < card.line_count; ++i)
            (text += '\n') += card.lines[i];
        return text;
    }
    void show_card() { card_ = card_text_of(overlays_.information_card(model, Frontend::X11)); }

    void rules(const Model& before, const Msg& msg, const Effects& fx) {
        if (interface_only(msg)) {
            expect(same_globe(before, model), "an interface message changed the globe");
            expect(!asks_for_globe_work(fx), "an interface message asked for globe work");
        }
        const FindSession &was = before.find, &is = model.find;
        const bool searched = !(was.text == is.text) || was.filter != is.filter;
        expect(is.revision == was.revision + (searched ? 1U : 0U),
               "the revision does not count the searches");
        expect(!searched || is.highlighted == Selection{},
               "a new search did not start from its best match");
        expect(!searched || (was.open && is.open), "a dismissed search changed");
        if (is.highlighted != was.highlighted && !searched) {
            const auto* h = std::get_if<HighlightFound>(&msg);
            expect(h != nullptr && h->revision == is.revision,
                   "a highlight from other results was accepted");
        }
        const auto* shown = std::get_if<SetShown>(&msg);
        expect(was.open == is.open || (shown != nullptr && shown->which == Shown::Find),
               "Find opened or closed unasked");
        // Only the reader, by the pane's own control or by asking for the list of keys in it, and a
        // refusal of what they asked.
        const Information &had = before.information, &has = model.information;
        const auto* settled = std::get_if<InformationSettled>(&msg);
        const bool refused = settled != nullptr && !settled->accepted;
        expect(had.open == has.open || refused ||
                   (shown != nullptr && (shown->which == Shown::Information ||
                                         (shown->which == Shown::Controls && shown->on))),
               "Information opened or closed unasked");
        expect(has.shown == pane_shown, "the model's layout is not the one on screen");
        expect(!refused || settled->request != had.request || has.open == has.shown,
               "a refused layout is still wanted");
        expect(!refused || settled->request == had.request || has.open == had.open,
               "a refusal withdrew another request");
        expect(!has.controls || has.open, "the controls are up in a pane that is not wanted");
        expect(shown == nullptr || (had.subject == has.subject && same_point(had.from, has.from) &&
                                    same_point(had.to, has.to)),
               "showing or hiding something changed what the card is about");
        expect(fx.recompose || before.selection == model.selection,
               "a changed selection is not shown");
        const bool measured = std::holds_alternative<Tick>(msg);
        expect(measured || (same_point(before.information.from, model.information.from) &&
                            same_point(before.information.to, model.information.to)),
               "the distance on the card changed without a measurement");
    }
    // The list is what a fresh search would find, and the model's highlight is on it.
    void rules_of_find() {
        const FindSession& find = model.find;
        expect(list.query() == find.text.view() && list.filter() == find.filter,
               "the list shows another search");
        const auto at = list.current();
        if (find.highlighted.kind != Selection::Kind::Nothing)
            expect(at == find.highlighted, "the highlight is not in the list");
        else
            expect(!at || list.highlighted() == 0, "the best match is not highlighted");
    }
    Overlays overlays_;
    std::string card_;
};

// The recorded messages as text, read back into a fresh model.
std::optional<Model> replay(const std::vector<Msg>& sent) {
    Model model = initial_model(Desk::kWide - Desk::kPane, Desk::kHigh);
    for (const auto& msg : sent) {
        char line[kTraceMaxLine + 1];
        const auto length = format_message(msg, line, sizeof line);
        const auto back = parse_message({line, length});
        if (!back)
            return std::nullopt;
        update(model, *back);
    }
    return model;
}

// The slice this state exists for (#114), step by step, on either kind of front end.
void test_journey(const World& world, Style style) {
    Desk desk(world, style);
    CHECK(desk.card_title() == "Selection" && desk.model.information.open);
    const Camera home = desk.model.camera;

    desk.send(SetShown{Shown::Find, true});
    CHECK(desk.model.find.open &&
          desk.list.results().size() == find_capacity(&*world.countries, &*world.places));
    desk.write("mexico");
    CHECK(desk.searches == 6 && desk.list.results().size() == 2);
    CHECK(world.countries->name(desk.list.current()->index) == "Mexico");
    desk.move(1);
    CHECK(desk.searches == 6); // moving does not search
    const auto city = desk.list.current();
    CHECK(city && city->kind == Selection::Kind::Place && desk.model.find.highlighted == *city);
    // Highlighting is not choosing.
    CHECK(desk.model.selection == Selection{} && desk.card_title() == "Selection");
    CHECK(same_camera(desk.model.camera, home) && desk.renders == 0 && desk.model.generation == 0);

    CHECK(desk.choose());
    CHECK(desk.model.selection == *city && desk.card_title() == "Mexico City");
    CHECK(desk.renders == 1 && desk.model.generation == 1);
    CHECK(desk.model.find.open == (style == Style::Inline));
    const Camera there = desk.model.camera;
    const std::string card = desk.card();

    // Hiding is one thing; the wider globe, when there is memory for it, is another.
    desk.send(SetShown{Shown::Information, false});
    CHECK(!desk.model.information.open && desk.pane_shown);
    CHECK(desk.renders == 1 && desk.model.generation == 1);
    // Refused: everything is as it was, and the reader can ask again.
    desk.lay_out(false);
    CHECK(desk.refusals == 1 && desk.pane_shown && desk.model.information.open);
    CHECK(desk.model.information.shown && desk.card() == card);
    CHECK(same_camera(desk.model.camera, there) && desk.model.generation == 1);
    desk.send(SetShown{Shown::Information, false});
    CHECK(desk.model.information.shown); // wanted, not yet done
    desk.lay_out(true);
    CHECK(!desk.model.information.shown);
    CHECK(!desk.pane_shown && desk.model.camera.width == Desk::kWide);
    CHECK(desk.renders == 2 && desk.model.generation == 2);
    CHECK(desk.model.selection == *city);

    desk.send(SetShown{Shown::Information, true});
    CHECK(desk.card() == card && desk.model.selection == *city);
    desk.lay_out(true);
    CHECK(desk.pane_shown && same_camera(desk.model.camera, there));
    CHECK(desk.card() == card);

    // The search is where it was left.
    desk.send(SetShown{Shown::Find, true});
    CHECK(desk.list.query() == "mexico" && desk.list.current() == city && desk.searches == 6);

    desk.send(PickResolved{});
    CHECK(desk.model.selection == Selection{} && desk.card_title() == "Selection");
    CHECK(desk.model.find.highlighted == *city); // the search does not depend on the selection
    CHECK(desk.broken == nullptr);
    if (desk.broken != nullptr)
        std::printf("  %s\n", desk.broken);
    const auto again = replay(desk.sent);
    CHECK(again && same_session(*again, desk.model));
}

void test_edges(const World& world) {
    {
        // No result: there is nothing to move to or to choose.
        Desk desk(world, Style::Floating);
        desk.send(SetShown{Shown::Find, true});
        desk.write("madison");
        CHECK(desk.list.results().empty() && !desk.list.by_rows(1) && !desk.list.to_row(0));
        CHECK(!desk.choose() && desk.model.selection == Selection{} && desk.model.find.open);
        desk.send(HighlightFound{desk.model.find.revision, {Selection::Kind::Country, 3}});
        // Accepted as intent, as the model has no catalog; the list has no such row to show.
        CHECK(!desk.list.current());
    }
    {
        // Dismissed in the middle of a search: kept, deaf, and restored.
        Desk desk(world, Style::Floating);
        desk.send(SetShown{Shown::Find, true});
        desk.write("gui");
        desk.move(2);
        const auto kept = desk.model.find;
        const auto late = desk.list.by_rows(1);
        desk.send(SetShown{Shown::Find, false});
        desk.type('n');
        desk.send(SetFindFilter{FindFilter::Cities});
        CHECK(late.has_value());
        desk.send(*late);
        CHECK(desk.model.find.text == kept.text && desk.model.find.filter == kept.filter &&
              desk.model.find.highlighted == kept.highlighted);
        const auto searches = desk.searches;
        desk.send(SetShown{Shown::Find, true});
        desk.send(SetShown{Shown::Find, true}); // asked for again
        CHECK(same_find(desk.model.find, kept) && desk.searches == searches);
        CHECK(desk.list.current() == kept.highlighted && desk.broken == nullptr);
    }
    {
        // A highlight made on results that were replaced before it arrived.
        Desk desk(world, Style::Inline);
        desk.send(SetShown{Shown::Find, true});
        desk.write("congo");
        const auto stale = desk.list.by_rows(1);
        desk.erase();
        CHECK(stale.has_value());
        desk.send(*stale);
        CHECK(desk.model.find.highlighted == Selection{} && desk.list.highlighted() == 0);
        // Typing the same text again is a new search with a new number.
        desk.type('o');
        desk.send(*stale);
        CHECK(desk.model.find.highlighted == Selection{} && desk.broken == nullptr);
        // Text and filter messages that change nothing search nothing.
        const auto before = desk.searches;
        desk.send(SetFindText{desk.model.find.text});
        desk.send(SetFindFilter{desk.model.find.filter});
        CHECK(desk.searches == before);
    }
    {
        // Find opened, used and closed in the middle of a drag: the drag goes on.
        Desk desk(world, Style::Floating);
        desk.send(PointerDown{2000, 100, 100});
        desk.send(PointerMove{2010, 120, 100});
        CHECK(presentation_held(desk.model));
        const Model during = desk.model;
        desk.send(SetShown{Shown::Find, true});
        desk.write("peru");
        desk.send(SetShown{Shown::Information, false});
        desk.send(SetShown{Shown::Find, false});
        CHECK(same_globe(desk.model, during) && presentation_held(desk.model));
        desk.send(PointerMove{2020, 140, 100});
        CHECK(desk.model.generation == during.generation + 1 && desk.broken == nullptr);
    }
    {
        // A click still waiting out the double-click window must not take the choice back, but an
        // open Find or a hidden pane does not cancel it either.
        Desk desk(world, Style::Floating);
        desk.send(PointerDown{2000, 100, 100});
        desk.send(PointerUp{2010});
        desk.send(SetShown{Shown::Find, true});
        desk.send(SetShown{Shown::Information, false});
        CHECK(desk.model.pick_pending);
        desk.write("japan");
        CHECK(desk.choose());
        CHECK(!desk.model.pick_pending && desk.card_title() == "Japan");
    }
    {
        // The card's subjects: a distance is not a city's card; the controls give way.
        Desk desk(world, Style::Floating);
        desk.send(SetShown{Shown::Find, true});
        desk.write("tokyo");
        CHECK(desk.choose() && desk.card_title() == "Tokyo");
        desk.send(SetShown{Shown::Controls, true});
        CHECK(desk.card_title() != "Tokyo" && desk.model.selection.kind == Selection::Kind::Place);
        desk.send(SetShown{Shown::Controls, false});
        CHECK(desk.card_title() == "Tokyo"); // the place is still selected, so its card is back
        desk.send(SetShown{Shown::Controls, true});
        desk.send(SetShown{Shown::Measure, true});
        CHECK(desk.card_title() == "Tokyo");
        desk.click(90, 100);
        CHECK(desk.card_title() == "Tokyo");
        desk.click(110, 100);
        CHECK(desk.card_title() == "Distance" && desk.model.view.measure_b);
        const std::string distance = desk.card();
        // Leaving Measure takes the points off the globe. The card is about them all the same.
        desk.send(SetShown{Shown::Measure, false});
        CHECK(!desk.model.view.measure_a && desk.card() == distance);
        desk.send(SetShown{Shown::Information, false});
        desk.send(SetShown{Shown::Information, true});
        CHECK(desk.card() == distance);
        // The list of keys covers the distance, and gives it back.
        desk.send(SetShown{Shown::Controls, true});
        CHECK(desk.card() != distance);
        desk.send(SetShown{Shown::Controls, false});
        CHECK(desk.card() == distance);
        desk.send(PickResolved{}); // clears Tokyo, not the distance
        CHECK(desk.model.selection == Selection{} && desk.card() == distance);
        desk.send(SetPreferences{{Units::Imperial}});
        CHECK(desk.card_title() == "Distance" && desk.card() != distance);
        desk.send(PickResolved{{Selection::Kind::Country, 3}});
        desk.send(PickResolved{});
        CHECK(desk.card_title() == "Selection" && desk.broken == nullptr);
    }
    {
        // A choice made with Information hidden does not bring it back: only the reader does.
        Desk desk(world, Style::Inline);
        desk.send(SetShown{Shown::Information, false});
        desk.lay_out(true);
        desk.send(SetShown{Shown::Find, true});
        desk.write("chad");
        CHECK(desk.choose() && !desk.model.information.open && !desk.pane_shown);
        desk.send(SetShown{Shown::Information, true});
        CHECK(desk.card_title() == "Chad" && desk.broken == nullptr);
        // Asking for the list of keys does: it has no other place. A refusal takes it down again.
        desk.lay_out(true);
        desk.send(SetShown{Shown::Information, false});
        desk.lay_out(true);
        desk.send(SetShown{Shown::Controls, true});
        CHECK(desk.model.information.open && desk.card_title() != "Chad");
        desk.lay_out(false);
        CHECK(!desk.model.information.open && !desk.model.information.controls);
        CHECK(!desk.pane_shown && desk.card_title() == "Chad" && desk.broken == nullptr);
    }
    {
        // A row this catalog does not have, from a trace of another edition, names nothing.
        Desk desk(world, Style::Inline);
        desk.send(PickResolved{{Selection::Kind::Place, 999999}});
        CHECK(desk.card_title() == "Selection");
    }
}

// What update() reports, and what a message must leave alone.
void test_reports() {
    Model m = initial_model(200, 200);
    const auto shown = [&](Shown which, bool on) { return update(m, SetShown{which, on}); };
    // Asked for again, Find still reports, so that its window can come forward. Closing twice does
    // not.
    CHECK(shown(Shown::Find, true).find && shown(Shown::Find, true).find);
    CHECK(shown(Shown::Find, false).find && !shown(Shown::Find, false).find);
    // Information reports a change only.
    CHECK(!shown(Shown::Information, true).information);
    CHECK(shown(Shown::Information, false).information);
    CHECK(!shown(Shown::Information, false).information && !m.information.open);
    CHECK(shown(Shown::Information, true).information && m.information.open);
    CHECK(!shown(Shown::Controls, false).information);
    // Answers that come late. A refusal of what is no longer wanted changes nothing; a layout that
    // was carried out is recorded, and asks for the one wanted now.
    const auto settled = [&](std::uint32_t request, bool wanted, bool accepted) {
        return update(m, InformationSettled{request, wanted, accepted}).information;
    };
    CHECK(m.information.request == 2); // hidden and shown again; asking twice is one request
    CHECK(!settled(1, false, false) && m.information.open);
    CHECK(settled(1, false, true) && m.information.open && !m.information.shown);
    CHECK(!settled(2, true, true) && m.information.shown);
    CHECK(!settled(2, true, false) && m.information.open);
    shown(Shown::Information, false); // still to be done when an older refusal arrives
    CHECK(!settled(2, true, false) && !m.information.open);
    // Hide, show, hide: the refusal of the first is not an answer to the third, though both asked
    // for the same layout.
    shown(Shown::Information, true);
    shown(Shown::Information, false);
    CHECK(m.information.request == 5);
    CHECK(!settled(3, false, false) && !m.information.open);
    CHECK(!settled(5, false, true) && !m.information.open && !m.information.shown);
    // Asking for the list of keys in a hidden pane is a request too. Its refusal withdraws it.
    shown(Shown::Controls, true);
    CHECK(m.information.request == 6 && m.information.open);
    CHECK(settled(6, true, false) && !m.information.open && !m.information.controls);
    shown(Shown::Information, true);
    CHECK(!settled(7, true, true) && m.information.shown);
    // Hiding the pane puts the list of keys away.
    shown(Shown::Controls, true);
    shown(Shown::Information, false);
    shown(Shown::Information, true);
    CHECK(!m.information.controls);

    // A finished measurement is what the card is about, whatever happens to the points.
    const Selection country{Selection::Kind::Country, 3}, city{Selection::Kind::Place, 4};
    std::uint64_t now = 1000;
    const auto click = [&](double x, double y) {
        update(m, PointerDown{now += 1000, x, y});
        update(m, PointerUp{now});
        return update(m, Tick{now + kPickDelayMs});
    };
    const auto measure = [&] {
        shown(Shown::Measure, true);
        CHECK(!click(80, 100).information); // the first point has no card
        const auto done = click(120, 90);
        CHECK(done.measured && done.information);
        CHECK(m.information.subject == InfoSubject::Distance);
        CHECK(same_point(m.view.measure_a, m.information.from) &&
              same_point(m.view.measure_b, m.information.to) &&
              !same_point(m.information.from, m.information.to));
        shown(Shown::Measure, false);
    };
    measure();
    CHECK(!shown(Shown::Controls, false).information); // there are none to put away
    CHECK(m.information.subject == InfoSubject::Distance);
    // Clearing nothing, or a city, leaves the distance. Clearing a country does not (as in 0.1.5).
    CHECK(!update(m, PickResolved{}).information);
    CHECK(update(m, PickResolved{city}).information);
    measure();
    CHECK(!update(m, PickResolved{}).information);
    CHECK(m.information.subject == InfoSubject::Distance && m.selection == Selection{});
    update(m, PickResolved{country});
    measure();
    CHECK(update(m, PickResolved{}).information);
    CHECK(m.information.subject == InfoSubject::Selected);
    // The controls stay up for a click on the sea, and go when there was something to clear.
    shown(Shown::Controls, true);
    CHECK(!update(m, PickResolved{}).information);
    CHECK(m.information.controls);
    // Picking the same place again brings its card back.
    update(m, PickResolved{city});
    shown(Shown::Controls, true);
    const auto again = update(m, PickResolved{city});
    CHECK(again.information && !again.recompose && !m.information.controls);
    CHECK(m.information.subject == InfoSubject::Selected);
    // Units rewrite a distance card and no other, also while there are points on the globe.
    CHECK(!update(m, SetPreferences{{Units::Imperial}}).information);
    shown(Shown::Measure, true);
    click(80, 100);
    click(120, 90);
    CHECK(update(m, SetPreferences{{Units::Metric}}).information);
    update(m, PickResolved{city});
    CHECK(!update(m, SetPreferences{{Units::Imperial}}).information);
    CHECK(m.view.measure_b && m.information.subject == InfoSubject::Selected);
    // A distance finished under the list of keys takes its place.
    click(80, 100);
    shown(Shown::Controls, true);
    CHECK(click(120, 90).information && !m.information.controls);
}

void test_trace_text() {
    const auto round = [](const Msg& msg) -> std::string {
        char line[kTraceMaxLine + 1];
        const auto n = format_message(msg, line, sizeof line);
        const auto back = parse_message({line, n});
        CHECK(n != 0 && back && back->index() == msg.index());
        char twice[kTraceMaxLine + 1] = "";
        if (back)
            format_message(*back, twice, sizeof twice);
        CHECK(std::string(line, n) == twice);
        return {line, n};
    };
    const auto text = [](const char* line) -> std::optional<std::string> {
        const auto msg = parse_message(line);
        if (const auto* t = msg ? std::get_if<SetFindText>(&*msg) : nullptr)
            return std::string(t->text.view());
        return std::nullopt;
    };
    CHECK(round(SetFindText{FindText("new york")}) == "query new%20york");
    CHECK(round(SetFindText{}) == "query");
    CHECK(round(SetFindText{FindText("100%#")}) == "query 100%25#");
    CHECK(round(SetFindFilter{FindFilter::Cities}) == "filter cities");
    CHECK(round(HighlightFound{7, {Selection::Kind::Place, 12}}) == "highlight 7 place 12");
    CHECK(round(HighlightFound{4294967295U, {}}) == "highlight 4294967295 none");
    CHECK(round(SetShown{Shown::Find, true}) == "show find on");
    CHECK(round(SetShown{Shown::Information, false}) == "show information off");
    CHECK(round(SetShown{Shown::Controls, true}) == "show controls on");
    CHECK(round(InformationSettled{0, false, true}) == "settled information 0 off accepted");
    CHECK(round(InformationSettled{4294967295U, true, false}) ==
          "settled information 4294967295 on refused");
    // The longest text, all of it escaped, still fits a line.
    const std::string longest(kFindQueryMax, ' ');
    CHECK(round(SetFindText{FindText(longest)}).size() <= kTraceMaxLine);
    CHECK(text("query a%2fb") == "a/b" && text("query %41") == "A");
    for (const char* bad : {"query a b",
                            "query %",
                            "query %2",
                            "query %zz",
                            "query %0A",
                            "query %80",
                            "query \x80",
                            "filter",
                            "filter places",
                            "highlight 1",
                            "highlight none",
                            "highlight -1 none",
                            "highlight 4294967296 none",
                            "highlight 1 place",
                            "highlight 1 sea 2",
                            "highlight 1 none 2",
                            "settled information 1 on",
                            "settled information on refused",
                            "settled information 4294967296 on refused",
                            "settled information 1 maybe refused",
                            "settled information 1 on done",
                            "settled find on accepted",
                            "show find",
                            "show find maybe",
                            "show sidebar on"})
        CHECK(!parse_message(bad));
    CHECK(!parse_message("query " + std::string(kFindQueryMax + 1, 'a')));
    CHECK(text(("query " + std::string(kFindQueryMax, 'a')).c_str()) ==
          std::string(kFindQueryMax, 'a'));
    // The bounded text itself.
    FindText t(std::string(kFindQueryMax + 9, 'x'));
    CHECK(t.view().size() == kFindQueryMax && !t.append('y'));
    t.erase_last();
    CHECK(t.view().size() == kFindQueryMax - 1 && !t.append('\n') && !t.append('\x80'));
    CHECK(FindText("ab") == FindText("a\tb") && !(FindText("ab") == FindText("abc")));
}

struct Rng {
    std::uint32_t state;
    std::uint32_t next() {
        state = state * 1664525U + 1013904223U;
        return state >> 8;
    }
    unsigned below(unsigned n) { return next() % n; }
};
// One reader action. Letters are common ones, so that searches find something.
void act(Desk& desk, Rng& rng, std::optional<HighlightFound>& late) {
    constexpr std::string_view kLetters = "aeinorstu mg";
    desk.now += rng.below(300);
    switch (rng.below(18)) {
    case 0:
        desk.send(SetShown{Shown::Find, false});
        break;
    case 1:
    case 2:
        desk.send(SetShown{Shown::Find, true});
        break;
    case 3:
    case 4:
        desk.type(kLetters[rng.below(static_cast<unsigned>(kLetters.size()))]);
        break;
    case 5:
        desk.erase();
        break;
    case 6:
        desk.send(SetFindFilter{static_cast<FindFilter>(rng.below(3))});
        break;
    case 7:
    case 8:
        desk.move(static_cast<int>(rng.below(9)) - 3);
        break;
    case 9:
        late = desk.list.by_rows(static_cast<int>(rng.below(5)));
        break;
    case 10:
        if (late)
            desk.send(*late);
        break;
    case 11:
        desk.choose();
        break;
    case 12:
    case 13:
        desk.send(SetShown{Shown::Information, rng.below(2) == 0});
        break;
    case 14:
        desk.lay_out(rng.below(3) != 0);
        break;
    case 15:
        desk.send(
            SetShown{rng.below(2) == 0 ? Shown::Controls : Shown::Measure, rng.below(3) != 0});
        break;
    case 16:
        desk.click(20 + rng.below(160), 20 + rng.below(160));
        break;
    default:
        if (rng.below(2) == 0) {
            desk.send(PickResolved{});
        } else {
            desk.send(PointerDown{desk.now, 100, 100});
            desk.send(PointerMove{desk.now += 10, 100.0 + rng.below(40), 90});
            desk.send(SetFindText{FindText("mid drag")});
            desk.send(PointerUp{desk.now += 10});
        }
        break;
    }
}
const char* run_session(const World& world, std::uint32_t seed, Fault fault) {
    Rng rng{seed * 2654435761U + 1};
    Desk desk(world, seed % 2 == 0 ? Style::Floating : Style::Inline, fault);
    std::optional<HighlightFound> late;
    for (unsigned n = 0; n != 80 && desk.broken == nullptr; ++n)
        act(desk, rng, late);
    if (desk.broken != nullptr || fault != Fault::None)
        return desk.broken;
    // Rebuilt from text.
    const auto again = replay(desk.sent);
    if (!again || !same_session(*again, desk.model))
        return "the trace does not rebuild the session";
    // The other kind of front end, given the same messages: the same session, card and list.
    Desk other(world, seed % 2 == 0 ? Style::Inline : Style::Floating);
    std::size_t picks = 0;
    for (const auto& msg : desk.sent) {
        // A pick the other desk resolves itself arrives inside its own Tick.
        if (other.sent.size() > picks && std::holds_alternative<PickResolved>(msg) &&
            std::holds_alternative<PickResolved>(other.sent.back()) &&
            other.sent.size() == static_cast<std::size_t>(&msg - desk.sent.data()) + 1)
            continue;
        other.send(msg);
    }
    if (other.broken != nullptr)
        return other.broken;
    if (!same_session(other.model, desk.model) || other.card() != desk.card() ||
        other.list.current() != desk.list.current())
        return "two front ends disagree about one session";
    return nullptr;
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
    test_journey(world, Style::Floating);
    test_journey(world, Style::Inline);
    test_edges(world);
    test_reports();
    test_trace_text();
    const auto first = number(2, 0), count = number(3, 400);
    for (std::uint32_t seed = first; seed != first + count && test::failures() == 0; ++seed) {
        const char* broken = run_session(world, seed, Fault::None);
        CHECK(broken == nullptr);
        if (broken != nullptr)
            std::printf("  seed %u: %s\n", seed, broken);
    }
    for (unsigned f = 1; argc <= 2 && f < std::size(kFaultNames); ++f) {
        const char* rule = nullptr;
        std::uint32_t seed = 0;
        for (; seed != 200 && rule == nullptr; ++seed)
            rule = run_session(world, seed, static_cast<Fault>(f));
        std::printf("control '%s': %s after %u seeds\n", kFaultNames[f],
                    rule != nullptr ? rule : "never caught", seed);
        CHECK(rule != nullptr);
    }
    return TEST_MAIN_RESULT();
}
