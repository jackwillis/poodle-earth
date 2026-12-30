// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// Replays one trace file inside a Classic timing build and says when to stop (#381). Portable and
// allocation-free: the front end reads the file, supplies the clock and the settled facts, applies
// the messages and writes the records. Release builds do not include this header.
//
// The file is an ordinary trace (globe/trace.hpp) plus three lines that only this runner reads:
//
//   wait settled TIMEOUT_MS      1..600000; go on once the shown frame has settled
//   names country on|off         the View menu's Country Names, for a comparison run (#346)
//   check window                 before every step: read the window back (window_check.hpp)
//
// They are not Msgs and parse_message still rejects them, so no existing trace changes meaning, and
// X11 --strict-script refuses a file that has one instead of replaying it without. Every replay
// ends with an implicit final wait, so a trace needs no wait line to be replayed here. A names line
// stands directly between two waits: the setting changes on a settled frame, and nothing is
// replayed until its own change is on the screen. Only a trace that checks the window may have a
// `resize` line, which resizes the real window. Its times are not performance evidence.
//
// The whole file is checked before anything is replayed. Each message goes out in an event-loop
// turn of its own, no sooner after the step before it than the trace recorded, and is stamped with
// the time it goes out: update() also gets Ticks from the real clock, and a slow machine must not
// make a recorded drag look paused.
#pragma once
#include "globe/app.hpp"
#include "globe/shown_frame.hpp"
#include "globe/trace.hpp"
#include "model_state.hpp"
#include "timing_log.hpp"
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <variant>
namespace globe {

inline constexpr std::size_t kReplayMaxBytes = 32768;
inline constexpr std::uint32_t kReplayMaxWaitMs = 600000;
inline constexpr std::uint32_t kReplayFinalWaitMs = 120000;
inline constexpr std::uint64_t kReplayMaxGapMs = 60000; // between consecutive timed messages

// Turns CR and CR LF line ends into LF in place and returns the new size. A transfer or SimpleText
// may leave CR alone, and a CR-only file that starts with a comment would read as one long comment.
inline std::size_t normalize_line_ends(char* text, std::size_t size) {
    std::size_t out = 0;
    for (std::size_t i = 0; i < size; ++i) {
        if (text[i] == '\r') {
            text[out++] = '\n';
            if (i + 1 < size && text[i + 1] == '\n')
                ++i;
        } else
            text[out++] = text[i];
    }
    return out;
}

// The message's time field, or null for a message that has none.
template <std::size_t Index = 0> std::uint64_t* message_time(Msg& msg) {
    if (auto* m = std::get_if<Index>(&msg)) {
        if constexpr (requires { m->time_ms; })
            return &m->time_ms;
        else
            return nullptr;
    } else if constexpr (Index + 1 < std::variant_size_v<Msg>)
        return message_time<Index + 1>(msg);
    return nullptr;
}

enum class ReplayLineKind : std::uint8_t {
    Ignored,
    Message,
    Wait,
    Names,
    CheckWindow,
    Resize,
    Unsupported,
    Invalid
};
struct ReplayLine {
    ReplayLineKind kind = ReplayLineKind::Invalid;
    std::optional<Msg> msg;       // set exactly when kind is Message or Resize
    std::uint32_t timeout_ms = 0; // of a Wait
    bool names_on = false;        // of a Names
};
// Unsupported lines are valid trace messages that would make the replay lie: `refined` and
// `elevation` report work and data the application reports itself, `resize` past the limits of the
// window's size box could not happen, and `key quit` would end the run before its last wait.
inline constexpr int kReplayMinGlobe = 160, kReplayMaxGlobe = 1200;
inline ReplayLine classify_replay_line(std::string_view line) {
    std::string_view words[4];
    std::size_t count = 0;
    for (std::size_t at = 0; at < line.size() && count < 4;) {
        const auto start = line.find_first_not_of(" \t", at);
        if (start == std::string_view::npos)
            break;
        const auto end = line.find_first_of(" \t", start);
        words[count++] = line.substr(start, end == std::string_view::npos ? end : end - start);
        at = end == std::string_view::npos ? line.size() : end;
    }
    if (count > 0 && words[0] == "wait") {
        std::uint32_t value = 0;
        bool ok = count == 3 && words[1] == "settled" && words[2].size() <= 6;
        for (const char c : words[2]) {
            ok = ok && c >= '0' && c <= '9';
            if (ok)
                value = value * 10 + static_cast<std::uint32_t>(c - '0');
        }
        if (!ok || value == 0 || value > kReplayMaxWaitMs)
            return {};
        return {ReplayLineKind::Wait, std::nullopt, value};
    }
    if (count > 0 && words[0] == "names") {
        if (count != 3 || words[1] != "country" || (words[2] != "on" && words[2] != "off"))
            return {};
        return {ReplayLineKind::Names, std::nullopt, 0, words[2] == "on"};
    }
    if (count > 0 && words[0] == "check") {
        if (count != 2 || words[1] != "window")
            return {};
        return {ReplayLineKind::CheckWindow, std::nullopt, 0};
    }
    const TraceLine trace = classify_trace_line(line);
    if (trace.kind == TraceLineKind::ignored)
        return {ReplayLineKind::Ignored, std::nullopt, 0};
    if (!trace.msg)
        return {};
    const Msg& msg = *trace.msg;
    const auto* command = std::get_if<CommandIssued>(&msg);
    if (std::holds_alternative<RefinementFinished>(msg) ||
        std::holds_alternative<RegisterElevation>(msg) ||
        (command != nullptr && command->command == Command::Quit))
        return {ReplayLineKind::Unsupported, std::nullopt, 0};
    if (const auto* size = std::get_if<Resize>(&msg)) {
        const auto fits = [](int side) {
            return side >= kReplayMinGlobe && side <= kReplayMaxGlobe;
        };
        if (!fits(size->width) || !fits(size->height))
            return {ReplayLineKind::Unsupported, std::nullopt, 0};
        return {ReplayLineKind::Resize, msg, 0};
    }
    return {ReplayLineKind::Message, msg, 0};
}

// What became of the trace file. Only Ready is replayed; the first three come from the file reader.
enum class ReplayStatus : std::uint8_t {
    NoTrace,     // no such file: the program runs as usual and does not quit by itself
    Unreadable,  // it exists but could not be read
    TooLarge,    // over kReplayMaxBytes
    Ready,       //
    Empty,       // no messages and no waits
    CutOff,      // the last line has no end-of-line, so the file may be a partial copy
    Invalid,     // a line that is neither a trace line nor a wait
    Unsupported, // see classify_replay_line
    BadTime,     // time runs backwards, or jumps more than kReplayMaxGapMs
    Misplaced,   // a names line not directly between two waits, or a check line after a step
};
inline const char* replay_status_name(ReplayStatus status) {
    switch (status) {
    case ReplayStatus::NoTrace:
        return "no-trace";
    case ReplayStatus::Unreadable:
        return "unreadable";
    case ReplayStatus::TooLarge:
        return "too-large";
    case ReplayStatus::Ready:
        return "ready";
    case ReplayStatus::Empty:
        return "empty";
    case ReplayStatus::CutOff:
        return "cut-off";
    case ReplayStatus::Invalid:
        return "invalid";
    case ReplayStatus::Unsupported:
        return "unsupported";
    case ReplayStatus::BadTime:
        return "bad-time";
    case ReplayStatus::Misplaced:
        return "misplaced";
    }
    return "unknown";
}
struct ReplayCheck {
    ReplayStatus status = ReplayStatus::NoTrace;
    std::size_t line = 0; // 1-based line at fault, or 0
    // Names lines count as messages: both are steps to send. Waits include the final one.
    std::uint32_t messages = 0, waits = 0;
    bool window = false; // the trace asks for the window check
};

// Checks a whole file (LF line ends). Nothing may be replayed unless the result is Ready.
inline ReplayCheck check_replay(std::string_view text) {
    ReplayCheck check;
    const auto fail = [&](ReplayStatus status, std::size_t line) {
        return ReplayCheck{status, line, 0, 0, false};
    };
    if (text.size() > kReplayMaxBytes)
        return fail(ReplayStatus::TooLarge, 0);
    std::optional<std::uint64_t> last_time;
    std::size_t number = 0;
    auto before = ReplayLineKind::Ignored; // the last line that was a step
    for (std::size_t at = 0; at < text.size();) {
        ++number;
        const auto end = text.find('\n', at);
        if (end == std::string_view::npos)
            return fail(ReplayStatus::CutOff, number);
        ReplayLine line = classify_replay_line(text.substr(at, end - at));
        at = end + 1;
        const bool message =
            line.kind == ReplayLineKind::Message || line.kind == ReplayLineKind::Resize;
        if ((line.kind == ReplayLineKind::Names && before != ReplayLineKind::Wait) ||
            (message && before == ReplayLineKind::Names) ||
            (line.kind == ReplayLineKind::CheckWindow && before != ReplayLineKind::Ignored))
            return fail(ReplayStatus::Misplaced, number);
        if (line.kind != ReplayLineKind::Ignored)
            before = line.kind;
        switch (line.kind) {
        case ReplayLineKind::Ignored:
            break;
        case ReplayLineKind::Invalid:
            return fail(ReplayStatus::Invalid, number);
        case ReplayLineKind::Unsupported:
            return fail(ReplayStatus::Unsupported, number);
        case ReplayLineKind::Wait:
            ++check.waits;
            break;
        case ReplayLineKind::Names:
            ++check.messages;
            break;
        case ReplayLineKind::CheckWindow:
            check.window = true;
            break;
        case ReplayLineKind::Resize:
            if (!check.window)
                return fail(ReplayStatus::Unsupported, number);
            [[fallthrough]];
        case ReplayLineKind::Message:
            ++check.messages;
            if (const auto* time = message_time(*line.msg)) {
                if (last_time && (*time < *last_time || *time - *last_time > kReplayMaxGapMs))
                    return fail(ReplayStatus::BadTime, number);
                last_time = *time;
            }
            break;
        }
    }
    if (check.messages + check.waits == 0)
        return fail(ReplayStatus::Empty, 0);
    ++check.waits;
    check.status = ReplayStatus::Ready;
    return check;
}

// What the front end still has to do before the frame on screen is the settled one. A finished
// render job alone is not enough: Classic then converts the frame and copies it in bands.
struct ReplayPresentation {
    bool foreground = false;
    bool job_unfinished = false;  // RefineRunner::unfinished(): running, given up or refused
    bool redraw = false;          // a render is owed
    bool dirty = false;           // the working frame is ahead of the converted image
    bool quick = false;           // the shown frame has the cheap overlays
    bool bar = false;             // or a progress bar
    bool copying = false;         // a capture or copy bands are pending
    bool settle_unlogged = false; // the refinement's settle has not been recorded yet
    bool update_event = false;    // the window has an update event waiting
};
inline bool replay_settled(const Model& model, const ReplayPresentation& p) {
    // A plain click picks only after the double-click window, so a pending pick is unfinished too.
    return p.foreground && frame_settled(model, p.job_unfinished) && !model.refine_active &&
           !model.pick_pending && !presentation_held(model) && !p.redraw && !p.dirty && !p.quick &&
           !p.bar && !p.copying && !p.settle_unlogged && !p.update_event;
}

enum class ReplayOutcome : std::uint8_t { None, Completed, Timeout, Interrupted };
inline const char* replay_outcome_name(ReplayOutcome outcome) {
    switch (outcome) {
    case ReplayOutcome::None:
        return "none";
    case ReplayOutcome::Completed:
        return "completed";
    case ReplayOutcome::Timeout:
        return "timeout";
    case ReplayOutcome::Interrupted:
        return "interrupted";
    }
    return "unknown";
}

// A wait that ended, for its log record.
struct ReplayWait {
    std::uint32_t number = 0; // from 1
    std::size_t line = 0;     // 0 for the final wait, which has no line
    bool settled = false;     // else it timed out, which ends the replay
    std::uint64_t waited_ms = 0;
    std::uint32_t timeout_ms = 0;
};
// At most one of the three is set. `line` is the message's or the wait's own, 0 for the final wait.
struct ReplayStep {
    std::size_t line = 0;
    std::optional<Msg> msg;
    std::optional<bool> country_names; // show them or not, by the menu item's own path
    std::optional<ReplayWait> wait;
};

class TraceReplay {
  public:
    // Borrows `text`, which must stay unchanged until the replay ends. Active only if Ready.
    ReplayCheck load(std::string_view text) {
        *this = {};
        const ReplayCheck check = check_replay(text);
        if (check.status == ReplayStatus::Ready) {
            text_ = text;
            active_ = true;
        }
        return check;
    }
    bool active() const { return active_; }
    bool waiting() const { return active_ && wait_.number != 0; }
    ReplayOutcome outcome() const { return outcome_; }
    std::uint32_t messages_sent() const { return sent_; }
    std::uint32_t waits_settled() const { return settled_; }

    // Call once per event-loop turn, when no render is owed. `settled` matters only while
    // waiting(). Apply the returned message before the next call.
    ReplayStep poll(std::uint64_t now_ms, bool settled) {
        ReplayStep step;
        if (!active_)
            return step;
        if (!started_) {
            started_ = true;
            fetch(now_ms);
        }
        if (waiting()) {
            wait_.waited_ms = now_ms - since_ms_;
            // Past its deadline a wait has failed, even if the frame settled in that last turn.
            const bool late = wait_.waited_ms > wait_.timeout_ms;
            if (!settled && !late)
                return step;
            wait_.settled = !late;
            step.wait = wait_;
            step.line = wait_.line;
            const bool last = wait_.line == 0;
            if (late)
                finish(ReplayOutcome::Timeout);
            else {
                ++settled_;
                if (last)
                    finish(ReplayOutcome::Completed);
                else
                    fetch(now_ms);
            }
        } else if (now_ms >= due_ms_) {
            step.line = line_;
            step.msg = next_;
            step.country_names = next_names_;
            if (step.msg)
                if (auto* time = message_time(*step.msg))
                    *time = now_ms;
            ++sent_;
            fetch(now_ms);
        }
        return step;
    }
    // Someone used the machine during the replay, so what follows is not the trace any more.
    void interrupt() {
        if (active_)
            finish(ReplayOutcome::Interrupted);
    }
    // When to call poll() next; now or earlier means at once. Only while active().
    std::uint64_t wake_ms(std::uint64_t now_ms, bool settled) const {
        if (!started_ || (waiting() && settled))
            return now_ms;
        return waiting() ? since_ms_ + wait_.timeout_ms + 1 : due_ms_;
    }

  private:
    void finish(ReplayOutcome outcome) {
        active_ = false;
        outcome_ = outcome;
    }
    // Reads the step after the one that ended at `now_ms`: a message and when it is due, or a wait
    // that starts now. check_replay() accepted every line.
    void fetch(std::uint64_t now_ms) {
        const std::uint32_t waits = waits_;
        wait_ = {};
        next_.reset();
        next_names_.reset();
        since_ms_ = due_ms_ = now_ms;
        while (at_ < text_.size()) {
            const auto end = text_.find('\n', at_);
            ReplayLine line = classify_replay_line(text_.substr(at_, end - at_));
            at_ = end + 1;
            ++line_;
            if (line.kind == ReplayLineKind::Wait) {
                wait_ = {waits_ = waits + 1, line_, false, 0, line.timeout_ms};
                return;
            }
            if (line.kind == ReplayLineKind::Names) {
                next_names_ = line.names_on;
                return;
            }
            if (line.kind == ReplayLineKind::Message || line.kind == ReplayLineKind::Resize) {
                next_ = line.msg;
                if (const auto* time = message_time(*next_)) {
                    if (trace_ms_)
                        due_ms_ += *time - *trace_ms_;
                    trace_ms_ = *time;
                }
                return;
            }
        }
        wait_ = {waits_ = waits + 1, 0, false, 0, kReplayFinalWaitMs};
    }

    std::string_view text_;
    std::size_t at_ = 0, line_ = 0;
    std::optional<Msg> next_; // the step to send: this or next_names_
    std::optional<bool> next_names_;
    std::optional<std::uint64_t> trace_ms_; // the recorded time of the last timed message
    std::uint64_t due_ms_ = 0, since_ms_ = 0;
    ReplayWait wait_; // number 0: not waiting
    std::uint32_t sent_ = 0, waits_ = 0, settled_ = 0;
    ReplayOutcome outcome_ = ReplayOutcome::None;
    bool active_ = false, started_ = false;
};

// The replay's lines in the timing log. "replay" follows "launch" and says what file was found, by
// size and CRC-32 after normalize_line_ends(); "wait" follows each wait and says where the program
// had got to (model_state.hpp); "replay_end" says how the replay ended and precedes "quit".
inline bool log_replay_record(TimingLog& log, std::uint64_t t_ms, const ReplayCheck& check,
                              std::size_t bytes, std::uint32_t crc) {
    auto record = log.record("replay");
    record.number("t_ms", t_ms).text("status", replay_status_name(check.status));
    if (check.status != ReplayStatus::NoTrace)
        record.number("line", check.line)
            .number("bytes", bytes)
            .number("crc32", crc)
            .number("messages", check.messages)
            .number("waits", check.waits);
    if (check.window)
        record.flag("window_check", true);
    return log.commit(record);
}
inline bool log_wait_record(TimingLog& log, std::uint64_t t_ms, const ReplayWait& wait,
                            const Model& model) {
    auto record = log.record("wait");
    record.number("t_ms", t_ms)
        .number("wait", wait.number)
        .number("line", wait.line)
        .text("outcome", wait.settled ? "settled" : "timeout")
        .number("waited_ms", wait.waited_ms)
        .number("timeout_ms", wait.timeout_ms)
        .number("generation", model.generation)
        .text("state", ModelState(model).text());
    return log.commit(record);
}
inline bool log_replay_end_record(TimingLog& log, std::uint64_t t_ms, const TraceReplay& replay) {
    auto record = log.record("replay_end");
    record.number("t_ms", t_ms)
        .text("outcome", replay_outcome_name(replay.outcome()))
        .number("messages", replay.messages_sent())
        .number("waits", replay.waits_settled());
    return log.commit(record);
}

} // namespace globe
