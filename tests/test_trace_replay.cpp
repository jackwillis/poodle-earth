// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// The Classic trace replay (#381), without the Toolbox: a small front end with a fake clock, a fake
// render job and a fake screen runs the real update(), ClassicPresentation, SettleTimer,
// TraceReplay and TimingLog in the order src/platform/os9/main.cpp does. It is a model of that
// loop, not the loop: it proves nothing about QuickDraw, events or files. With --emit NAME it
// prints the log of one session, which tests/test_classic_timing_report.py feeds to the host
// report.
#include "check.hpp"
#include "classic_present.hpp"
#include "globe/crc32.hpp"
#include "settle_timer.hpp"
#include "trace_replay.hpp"
#include "trace_script.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>
using namespace globe;
namespace {
constexpr int kRows = 100;
struct Options {
    std::uint64_t start_ms = 50000;
    std::uint64_t turn_ms = 4; // how long each loop turn takes
    int job_turns = 20;        // turns a refinement needs; 0 never finishes
    std::uint64_t interrupt_ms = 0, kill_ms = 0;
    // Drag frames cost this much with country names off, and this much more with them on.
    std::uint64_t frame_us = 40000, place_us = 500, draw_us = 3000;
    bool ignore_copying = false; // negative control: call the frame settled once it is rendered
};
struct Session {
    Options opt;
    Model model = initial_model(160, 120);
    TraceReplay replay;
    TimingLog log;
    std::string file; // what reached the disk
    ClassicPresentation presentation;
    SettleTimer settle;
    std::uint64_t now = 0, wake = 0;
    std::uint64_t frame = 1; // identifies the content of the working frame
    std::uint64_t image = 0; // and of the converted one
    std::vector<std::uint64_t> screen = std::vector<std::uint64_t>(kRows, 0);
    int job_left = -1;
    bool job_unfinished = false, redraw = true, dirty = false, update_event = false;
    unsigned settles = 0, updates = 0, drags = 0, toggles = 0;
    bool country_names = true;
    DragCounts drag;
    std::vector<DragCounts> drag_records;
    std::vector<Camera> drag_cameras; // of every held frame
    std::vector<Msg> sent;
    std::vector<ReplayWait> waits;
    std::vector<bool> screen_whole; // at each wait's end: every row shows the working frame
    ReplayCheck check;
    bool quit_cleanly = false;

    std::uint64_t since() const { return now - opt.start_ms; }
    void flush() {
        file += log.pending();
        log.clear_pending();
    }
    void apply(const Msg& msg) {
        const auto generation = model.generation;
        const auto stage = model.stage;
        const bool was_held = presentation_held(model);
        if (std::holds_alternative<PointerDown>(msg))
            drag = {};
        const auto fx = update(model, msg);
        if (std::holds_alternative<PointerUp>(msg) && was_held && drag.frames != 0) {
            drag.country_names = country_names;
            drag.cadence = 4;
            const auto on_disk = file.size();
            CHECK(log_drag_record(log, since(), drag));
            CHECK(file.size() == on_disk);
            drag_records.push_back(drag);
            ++drags;
        }
        if (generation != model.generation) {
            presentation.cancel();
            job_left = -1;
            job_unfinished = false;
        }
        if (fx.refine) {
            if (stage != QualityStage::Refine) {
                settle.start(now);
                dirty = false;
            }
            job_left = opt.job_turns;
            job_unfinished = true;
        }
        if (fx.wake_after_ms)
            wake = now + fx.wake_after_ms;
        redraw |= fx.redraw;
        // Nothing is on this globe to pick; a click off it is not reported at all (app.hpp).
        if (fx.pick && std::hypot(fx.pick_at.x - model.camera.center_x,
                                  fx.pick_at.y - model.camera.center_y) <= model.camera.radius_px)
            apply(PickResolved{});
    }
    ReplayPresentation facts() const {
        return {true,
                job_unfinished,
                redraw,
                dirty && !opt.ignore_copying,
                false,
                false,
                !opt.ignore_copying && presentation.pending(model.generation),
                settle.pending() && !opt.ignore_copying,
                update_event};
    }
    bool settled() const { return replay_settled(model, facts()); }
    // Mirrors Application::replay_turn.
    bool replay_turn() {
        if (redraw || !replay.active())
            return false;
        const auto step = replay.poll(now, replay.waiting() && settled());
        CHECK((step.msg ? 1 : 0) + (step.wait ? 1 : 0) + (step.country_names ? 1 : 0) <= 1);
        if (step.msg) {
            sent.push_back(*step.msg);
            if (std::holds_alternative<Repaint>(*step.msg))
                update_event = true;
            else {
                apply(*step.msg);
                if (std::holds_alternative<PointerUp>(*step.msg) && dirty &&
                    model.stage != QualityStage::Moving && !redraw)
                    presentation.request(model.generation);
            }
        }
        if (step.country_names && *step.country_names != country_names) {
            CHECK(settled()); // the wait before it saw to that
            country_names = !country_names;
            ++toggles;
            ++frame; // the composed frame differs, as present() says
            dirty = true;
            presentation.request(model.generation);
        }
        if (step.wait) {
            waits.push_back(*step.wait);
            screen_whole.push_back(
                std::all_of(screen.begin(), screen.end(), [&](auto v) { return v == frame; }));
            log_wait_record(log, since(), *step.wait, model);
            if (!replay.active())
                log_replay_end_record(log, since(), replay);
            flush();
        }
        return !replay.active();
    }
    void present_step() {
        if (presentation.needs_capture(model.generation)) {
            image = frame;
            presentation.begin(model.generation, kRows);
            dirty = false;
        } else if (presentation.active(model.generation)) {
            std::fill(screen.begin() + presentation.first(), screen.begin() + presentation.end(),
                      image);
            presentation.submitted(model.generation);
        }
    }
    void run(std::string text, const Options& options) {
        opt = options;
        now = opt.start_ms;
        text.resize(normalize_line_ends(text.data(), text.size()));
        log.start(1797163200, 0x00a1b2c3U);
        auto launch = log.record("launch");
        launch.text("revision", "0123456789abcdef0123456789abcdef01234567")
            .flag("timing_build", true);
        log.commit(launch);
        check = replay.load(text);
        log_replay_record(log, since(), check, text.size(),
                          crc32(reinterpret_cast<const std::uint8_t*>(text.data()), text.size()));
        flush();
        apply(RegisterElevation{0, 360, 180});
        apply(Tick{now});
        for (int turns = 0; replay.active() && turns < 2000000; ++turns) {
            if (opt.kill_ms && since() >= opt.kill_ms)
                return; // no quit record, nothing flushed
            if (wake && now >= wake) {
                wake = 0;
                apply(Tick{now});
            }
            if (replay_turn())
                break;
            if (redraw) {
                presentation.cancel();
                image = ++frame;
                std::fill(screen.begin(), screen.end(), image);
                redraw = dirty = false;
                if (presentation_held(model)) {
                    const auto us = opt.frame_us + (country_names ? opt.place_us + opt.draw_us : 0);
                    drag.frame_us += us;
                    drag.frame_max_us = std::max(drag.frame_max_us, us);
                    if (country_names) {
                        drag.selections += drag.name_frames % 4 == 0 ? 1 : 0;
                        ++drag.name_frames;
                        drag.place_us += opt.place_us;
                        drag.draw_us += opt.draw_us;
                    }
                    ++drag.frames;
                    drag_cameras.push_back(model.camera);
                }
            }
            if (!presentation_held(model))
                present_step();
            if (job_left > 0) {
                ++frame; // the job painted another band
                dirty = true;
                if (--job_left == 0) {
                    job_unfinished = false;
                    apply(RefinementFinished{model.generation, model.refine_level});
                }
                if (!presentation_held(model))
                    presentation.request(model.generation);
            }
            if (model.stage == QualityStage::Refine && !job_unfinished && settle.pending() &&
                !presentation.pending(model.generation) && !dirty && settle.settle(now)) {
                log_settle_record(log, since(), settle, {});
                ++settles;
                flush();
            }
            if (update_event) {
                update_event = false;
                ++updates;
            }
            now += opt.turn_ms;
            // Sleep as WaitNextEvent would, so a missing wake shows up as a hang (turn limit).
            const bool work = job_left > 0 || redraw || update_event ||
                              (!presentation_held(model) && presentation.pending(model.generation));
            if (!work && replay.active()) {
                auto until =
                    std::max<std::uint64_t>(1, replay.wake_ms(now, replay.waiting() && settled()));
                if (wake)
                    until = std::min(until, wake);
                now = std::max(now, until);
            }
            if (opt.interrupt_ms && since() >= opt.interrupt_ms && replay.active()) {
                replay.interrupt();
                log_replay_end_record(log, since(), replay);
            }
        }
        auto quit = log.record("quit");
        quit.number("t_ms", since())
            .number("settles", settles)
            .number("drags", drags)
            .number("dropped", log.dropped());
        log.commit(quit);
        flush();
        quit_cleanly = true;
    }
};
std::string read_text(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}
std::size_t count(std::string_view text, std::string_view part) {
    std::size_t n = 0;
    for (auto at = text.find(part); at != std::string_view::npos; at = text.find(part, at + 1))
        ++n;
    return n;
}
constexpr const char* kTwoWaits = "# turn, settle, zoom, settle\n"
                                  "down 1000 80 60\nmove 1020 90 60\nmove 1040 100 62\nup 1060\n"
                                  "wait settled 5000\n"
                                  "wheel 1100 2\n";
// The text form of a message without its time, for comparing sequences.
std::string untimed(Msg msg) {
    if (auto* time = message_time(msg))
        *time = 0;
    char line[kTraceMaxLine + 1];
    return {line, format_message(msg, line, sizeof line)};
}

void test_lines() {
    const auto kind = [](std::string_view line) { return classify_replay_line(line).kind; };
    using K = ReplayLineKind;
    CHECK(kind("wait settled 30000") == K::Wait);
    CHECK(classify_replay_line("  wait\tsettled 30000 ").timeout_ms == 30000);
    CHECK(kind("wait settled 600000") == K::Wait);
    for (const char* bad : {"wait", "wait settled", "wait settled 0", "wait settled 600001",
                            "wait settled -5", "wait settled 5s", "wait settled 5 6",
                            "wait refined 5", "waits settled 5", "wait settled 9999999999"})
        CHECK(kind(bad) == K::Invalid);
    CHECK(kind("names country on") == K::Names && kind(" names\tcountry off ") == K::Names);
    CHECK(classify_replay_line("names country on").names_on);
    CHECK(!classify_replay_line("names country off").names_on);
    for (const char* bad : {"names", "names country", "names country maybe", "names city off",
                            "names country off now", "names country ON", "name country on"})
        CHECK(kind(bad) == K::Invalid);
    CHECK(!parse_message("names country off"));
    CHECK(kind("") == K::Ignored && kind("# wait settled 5") == K::Ignored);
    CHECK(kind("down 0 1 2") == K::Message && kind("expose") == K::Message);
    CHECK(kind("down 0 1") == K::Invalid && kind("hello") == K::Invalid);
    for (const char* fact : {"refined 3 0", "elevation 0 360 180", "key 5 quit"})
        CHECK(kind(fact) == K::Unsupported);
    for (const char* size : {"resize 159 400", "resize 400 119", "resize 1201 400"})
        CHECK(kind(size) == K::Unsupported); // past the size box
    CHECK(kind("resize 400 300") == K::Resize && kind("check window") == K::CheckWindow);
    for (const char* bad : {"check", "check windows", "check window now", "Check window"})
        CHECK(kind(bad) == K::Invalid);
    CHECK(!parse_message("check window"));
    // The wait stays out of the trace grammar: both existing loaders treat it as they always did.
    CHECK(!parse_message("wait settled 30000"));
    std::vector<Msg> out;
    const auto strict = load_trace("tick 1\nwait settled 5\n", out, true);
    CHECK(!strict.ok && strict.bad_line == 2);
}
void test_check() {
    const auto is = [](std::string_view text, ReplayStatus status, std::size_t line) {
        const auto check = check_replay(text);
        TraceReplay replay;
        replay.load(text);
        CHECK(replay.active() == (status == ReplayStatus::Ready));
        if (status != ReplayStatus::Ready)
            CHECK(!replay.poll(1, true).msg && !replay.poll(2, true).wait);
        return check.status == status && check.line == line;
    };
    using S = ReplayStatus;
    CHECK(is(kTwoWaits, S::Ready, 0));
    CHECK(check_replay(kTwoWaits).messages == 5 && check_replay(kTwoWaits).waits == 2);
    CHECK(is("", S::Empty, 0) && is("# nothing\n\n", S::Empty, 0));
    CHECK(is("tick 1\nbogus\ntick 2\n", S::Invalid, 2));
    CHECK(is("tick 1\nrefined 1 0\n", S::Unsupported, 2));
    CHECK(is("move 5 100 45.123\nmove 9 100 45.1", S::CutOff, 2)); // still parses, but was cut
    // A names line stands directly between two waits; comments do not count, and the implicit final
    // wait does.
    CHECK(is("wait settled 5\n# c\nnames country off\n\nwait settled 5\ntick 1\n", S::Ready, 0));
    CHECK(is("wait settled 5\nnames country off\n", S::Ready, 0));
    // Only a trace that checks the window may resize it, and it says so before its first step.
    CHECK(is("resize 400 300\n", S::Unsupported, 1));
    CHECK(is("# c\ncheck window\nresize 400 300\n", S::Ready, 0));
    CHECK(is("tick 1\ncheck window\n", S::Misplaced, 2));
    CHECK(is("wait settled 5\nresize 400 300\ncheck window\n", S::Unsupported, 2));
    CHECK(is("check window\n", S::Empty, 0));
    CHECK(check_replay("check window\ntick 1\nresize 400 300\n").window);
    CHECK(check_replay("check window\ntick 1\nresize 400 300\n").messages == 2);
    CHECK(!check_replay("tick 1\n").window);
    CHECK(check_replay("wait settled 5\nnames country off\n").messages == 1);
    CHECK(is("names country off\nwait settled 5\n", S::Misplaced, 1));
    CHECK(is("tick 1\nnames country off\nwait settled 5\n", S::Misplaced, 2));
    CHECK(is("wait settled 5\nnames country off\ntick 1\n", S::Misplaced, 3));
    CHECK(is("wait settled 5\nnames country off\nnames country on\n", S::Misplaced, 3));
    CHECK(is("tick 5\ntick 4\n", S::BadTime, 2));
    CHECK(is("tick 5\nexpose\ntick 60005\n", S::Ready, 0));
    CHECK(is("tick 5\nexpose\ntick 60006\n", S::BadTime, 3));
    std::string big = "tick 1\n";
    big.append(kReplayMaxBytes - big.size() - 1, '#');
    big += '\n';
    CHECK(is(big, S::Ready, 0));
    CHECK(is(big + "\n", S::TooLarge, 0));
}
void test_line_ends() {
    const auto normal = [](std::string text) {
        text.resize(normalize_line_ends(text.data(), text.size()));
        return text;
    };
    CHECK(normal("# c\rtick 1\r") == "# c\ntick 1\n");
    CHECK(normal("a\r\nb\n\r\n\rc") == "a\nb\n\n\nc");
    CHECK(normal("").empty());
    // Why it is needed: unconverted, the CR-only file is one comment and replays nothing.
    CHECK(check_replay("# c\rtick 1\r\n").status == ReplayStatus::Empty);
}
// On time, every message goes out as recorded, shifted by one constant; late, never faster than
// recorded, and stamped with the time it really went out.
void test_timing() {
    constexpr const char* text = "down 1000 80 60\nmove 1016 90 60\nexpose\nup 1050\n";
    for (const std::uint64_t slow : {0U, 400U}) {
        TraceReplay replay;
        replay.load(text);
        std::vector<std::uint64_t> at;
        std::uint64_t now = 7000;
        for (int i = 0; i < 100 && !replay.waiting(); ++i) {
            now = std::max(now, replay.wake_ms(now, false));
            if (auto step = replay.poll(now, false); step.msg) {
                if (const auto* time = message_time(*step.msg))
                    CHECK(*time == now);
                at.push_back(now);
                CHECK(step.line == at.size()); // the window check names its scenario by it
                now += slow;
            }
        }
        CHECK(at.size() == 4);
        if (at.size() == 4) {
            if (slow == 0)
                CHECK(at[0] == 7000 && at[1] == 7016 && at[2] == 7016 && at[3] == 7050);
            else
                CHECK(at[1] == 7400 && at[2] == 7800 && at[3] == 8200);
        }
        CHECK(replay.messages_sent() == 4);
    }
}
void test_complete() {
    Session s;
    s.run(kTwoWaits, {});
    CHECK(s.quit_cleanly && s.replay.outcome() == ReplayOutcome::Completed);
    CHECK(s.sent.size() == 5 && s.waits.size() == 2);
    CHECK(s.waits[0].line == 6 && s.waits[0].timeout_ms == 5000 && s.waits[0].waited_ms > 0);
    CHECK(s.waits[1].line == 0 && s.waits[1].number == 2);
    CHECK(s.screen_whole == std::vector<bool>(2, true)); // the screen itself, not the flags
    CHECK(s.settles == 2);
    CHECK(count(s.file, "\"kind\":\"wait\"") == 2 && s.log.dropped() == 0);
    CHECK(s.file.find("\"kind\":\"replay_end\"") < s.file.find("\"kind\":\"quit\""));
    // Negative control: without the copy facts a wait ends while the bands are still going out.
    Session early;
    Options options;
    options.ignore_copying = true;
    early.run(kTwoWaits, options);
    CHECK(early.replay.outcome() == ReplayOutcome::Completed);
    CHECK(std::count(early.screen_whole.begin(), early.screen_whole.end(), false) > 0);
}
// Each fact alone keeps the frame unsettled, and so do an unfinished model and a pending pick.
void test_settled_facts() {
    Session s;
    s.run("tick 0\n", {});
    ReplayPresentation ok;
    ok.foreground = true;
    CHECK(replay_settled(s.model, ok));
    bool ReplayPresentation::* const flags[] = {
        &ReplayPresentation::foreground,   &ReplayPresentation::job_unfinished,
        &ReplayPresentation::redraw,       &ReplayPresentation::dirty,
        &ReplayPresentation::quick,        &ReplayPresentation::bar,
        &ReplayPresentation::copying,      &ReplayPresentation::settle_unlogged,
        &ReplayPresentation::update_event,
    };
    for (const auto flag : flags) {
        auto one = ok;
        one.*flag = !(one.*flag);
        CHECK(!replay_settled(s.model, one));
    }
    Model model = s.model;
    update(model, PointerDown{900000, 80, 60});
    update(model, PointerUp{900010});
    CHECK(model.pick_pending && !replay_settled(model, ok));
    model = s.model;
    update(model, Wheel{900000, 1});
    CHECK(!replay_settled(model, ok));
}
void test_endings() {
    Options stuck;
    stuck.job_turns = 0;
    Session timeout;
    timeout.run(kTwoWaits, stuck);
    CHECK(timeout.quit_cleanly && timeout.replay.outcome() == ReplayOutcome::Timeout);
    CHECK(timeout.waits.size() == 1 && !timeout.waits[0].settled);
    CHECK(timeout.waits[0].waited_ms > 5000 && timeout.waits[0].waited_ms < 5100);
    CHECK(timeout.sent.size() == 4); // nothing after the failed wait went out
    // A frame that settles only after the deadline is still a timeout.
    TraceReplay late;
    late.load("wait settled 100\n");
    CHECK(!late.poll(1000, false).wait);
    CHECK(late.wake_ms(1000, false) == 1101 && late.wake_ms(1000, true) == 1000);
    const auto step = late.poll(1101, true);
    CHECK(step.wait && !step.wait->settled && late.outcome() == ReplayOutcome::Timeout);
    TraceReplay just;
    just.load("wait settled 100\n");
    just.poll(1000, false);
    CHECK(just.poll(1100, true).wait->settled && just.active()); // the final wait is left

    Options touched;
    touched.interrupt_ms = 30;
    Session interrupted;
    interrupted.run(kTwoWaits, touched);
    CHECK(interrupted.quit_cleanly);
    CHECK(interrupted.replay.outcome() == ReplayOutcome::Interrupted);
    CHECK(interrupted.file.find("\"outcome\":\"interrupted\"") != std::string::npos);

    Session refused;
    refused.run("tick 1\nbogus\n", {});
    CHECK(refused.sent.empty() && refused.quit_cleanly);
    CHECK(refused.file.find("\"status\":\"invalid\",\"line\":2,") != std::string::npos);
    CHECK(count(refused.file, "replay_end") == 0);
}
// The same file through X11's strict loader and through the replay: the same messages in the same
// order, and the same view, selection, layers and style at the end.
void test_fixtures(const std::string& root) {
    unsigned replayed = 0;
    for (const char* name : {"trace1.txt", "bench_drag.txt", "click_expose.txt", "zoom_settled.txt",
                             "zoom_midjob.txt", "classic_held_uncover.txt"}) {
        const std::string text = read_text(root + "/tests/data/" + name);
        std::vector<Msg> expected;
        CHECK(load_trace(text, expected, true).ok && !expected.empty());
        Session s;
        s.run(text, {});
        if (s.check.status == ReplayStatus::Unsupported) {
            CHECK(text.find("resize") != std::string::npos); // the one reason in these files
            continue;
        }
        ++replayed;
        CHECK(s.replay.outcome() == ReplayOutcome::Completed);
        CHECK(s.screen_whole == std::vector<bool>(1, true));
        CHECK(s.sent.size() == expected.size());
        for (std::size_t i = 0; i < std::min(s.sent.size(), expected.size()); ++i)
            CHECK(untimed(s.sent[i]) == untimed(expected[i]));
        Model direct = initial_model(160, 120);
        update(direct, RegisterElevation{0, 360, 180});
        for (const Msg& msg : expected)
            update(direct, msg);
        const auto &a = direct.camera, &b = s.model.camera;
        CHECK(a.forward.x == b.forward.x && a.forward.y == b.forward.y &&
              a.forward.z == b.forward.z && a.up.x == b.up.x && a.up.y == b.up.y &&
              a.up.z == b.up.z && a.radius_px == b.radius_px);
        CHECK(direct.selection == s.model.selection);
        CHECK(direct.terrain_style == s.model.terrain_style);
        CHECK(direct.layers.graticule == s.model.layers.graticule &&
              direct.layers.borders == s.model.layers.borders);
        if (std::strcmp(name, "classic_held_uncover.txt") == 0)
            CHECK(s.updates == 1 && s.settles == 1); // refined while held, published at release
    }
    CHECK(replayed >= 5);
}
// The #346 comparison: nine turns along one path, the same number of frames in each, the names off
// and on in the planned order, and a settled frame between a change of setting and the next turn.
void test_names_cost(const std::string& root) {
    const std::string text = read_text(root + "/tests/classic-replay/names_cost.txt");
    for (const std::uint64_t slow : {4U, 60U, 250U}) {
        Session s;
        Options options;
        options.turn_ms = slow;
        s.run(text, options);
        CHECK(s.replay.outcome() == ReplayOutcome::Completed && s.log.dropped() == 0);
        CHECK(s.screen_whole == std::vector<bool>(s.waits.size(), true));
        CHECK(s.drags == 9 && s.drag_records.size() == 9 && s.toggles == 5);
        CHECK(count(s.file, "\"kind\":\"drag\"") == 9);
        const bool on[] = {true, false, true, true, false, false, true, true, false};
        for (std::size_t i = 0; i < std::min<std::size_t>(9, s.drag_records.size()); ++i) {
            const auto& drag = s.drag_records[i];
            CHECK(drag.country_names == on[i] && drag.frames == 60);
            CHECK(drag.name_frames == (on[i] ? 60 : 0) && drag.selections == (on[i] ? 15 : 0));
        }
        CHECK(s.drag_cameras.size() == 9 * 60);
        for (std::size_t i = 60; i < s.drag_cameras.size(); ++i) {
            const auto &a = s.drag_cameras[i], &b = s.drag_cameras[i % 60];
            CHECK(a.forward.x == b.forward.x && a.forward.y == b.forward.y &&
                  a.forward.z == b.forward.z && a.up.x == b.up.x && a.up.y == b.up.y &&
                  a.up.z == b.up.z && a.radius_px == b.radius_px);
        }
    }
    std::vector<Msg> out;
    CHECK(!load_trace(text, out, true).ok); // X11 --strict-script refuses it
}
// Where a wait says the program has got to: the model's own state, whole and in fixed form.
void test_state() {
    Model model = initial_model(160, 120);
    CHECK(ModelState(model).text() ==
          "facing 0.000000 0.342020 0.939693 up 0.000000 0.939693 -0.342020 radius 48.000000 "
          "selected none look map graticule on borders on");
    update(model, PickResolved{{Selection::Kind::Place, 4294967295U}});
    update(model, CommandIssued{1, Command::CycleStyle});
    update(model, CommandIssued{2, Command::ToggleBorders});
    // The longest there can be: nothing is cut off, and it fits in a log record.
    model.camera.forward = model.camera.up = {-1, -1, -1};
    model.camera.radius_px = 1e12;
    const ModelState longest(model);
    CHECK(longest.text().ends_with(" radius 1000000000000.000000 selected place 4294967295 look "
                                   "relief graticule on borders off"));
    TimingLog log;
    log.start(1797163200, 1);
    constexpr std::uint32_t kMost = UINT32_MAX;
    CHECK(log_wait_record(log, kMost, {kMost, kMost, false, kMost, kMost}, model));
    CHECK(log.pending().find(longest.text()) != std::string_view::npos);
}
// The other two traces of the acceptance kit (tools/classic-kit) also run to the end, and the held
// one gets both of its uncovers and publishes nothing until the release.
void test_kit_traces(const std::string& root) {
    for (const char* name : {"smoke.txt", "held_drag.txt"}) {
        Session s;
        s.run(read_text(root + "/tests/classic-replay/" + name), {});
        CHECK(s.replay.outcome() == ReplayOutcome::Completed && s.quit_cleanly);
        CHECK(s.screen_whole == std::vector<bool>(s.waits.size(), true));
        CHECK(s.log.dropped() == 0 && s.drags == 1);
        if (std::strcmp(name, "held_drag.txt") == 0)
            CHECK(s.updates == 2 && s.settles == 2);
    }
}
int emit(std::string_view name, const char* trace) {
    Options options;
    std::string text = kTwoWaits;
    if (name == "timeout")
        options.job_turns = 0;
    else if (name == "interrupted")
        options.interrupt_ms = 30;
    else if (name == "killed")
        options.kill_ms = 30;
    else if (name == "refused")
        text = "tick 1\nbogus\n";
    else if (name == "names-cost" && trace != nullptr)
        text = read_text(trace);
    else if (name == "trace") {
        std::fwrite(text.data(), 1, text.size(), stdout);
        return 0;
    } else if (name != "complete")
        return 2;
    Session s;
    s.run(text, options);
    std::fwrite(s.file.data(), 1, s.file.size(), stdout);
    return 0;
}
} // namespace
int main(int argc, char** argv) {
    if (argc > 2 && std::string_view(argv[1]) == "--emit")
        return emit(argv[2], argc > 3 ? argv[3] : nullptr);
    test_lines();
    test_check();
    test_line_ends();
    test_timing();
    test_complete();
    test_settled_facts();
    test_endings();
    test_state();
    if (argc > 1) {
        test_fixtures(argv[1]);
        test_names_cost(argv[1]);
        test_kit_traces(argv[1]);
    }
    return TEST_MAIN_RESULT();
}
