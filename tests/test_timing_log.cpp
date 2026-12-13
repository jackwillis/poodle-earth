// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// The Classic timing log's lines (#254). With --emit, prints a complete sample log built by the
// same code, which tests/test_classic_timing_report.py feeds to the host report.
#include "check.hpp"
#include "timing_log.hpp"
#include <cstdio>
#include <string>
#include <string_view>
using namespace globe;
namespace {
// A run like a Classic session: launch, two settles, quit.
void sample(TimingLog& log) {
    log.start(1797163200, 0x00a1b2c3U);
    auto launch = log.record("launch");
    launch.text("revision", "0123456789abcdef0123456789abcdef01234567")
        .text("version", "0.1.4")
        .flag("timing_build", true)
        .number("system_version", 0x0922)
        .number("screen_width", 1024)
        .number("screen_height", 768)
        .number("screen_depth", 16)
        .number("pane_width", 840)
        .number("pane_height", 700)
        .number("partition_bytes", 12582912) // 12 MB
        .number("free_bytes", 3145728);      // 3 MB
    log.commit(launch);
    // Settles through the front end's own path: the timer starts, settles once, the record follows.
    SettleTimer settle;
    for (std::uint64_t i = 0; i < 2; ++i) {
        const std::uint64_t done = 4000 + 9000 * i, start = done - (2100 + i);
        settle.start(start);
        if (settle.settle(done))
            log_settle_record(log, done, settle, {300, 41, 17, 88, 14, 9, 840, 700});
    }
    auto quit = log.record("quit");
    quit.number("t_ms", 30000).number("settles", 2).number("dropped", log.dropped());
    log.commit(quit);
}
} // namespace
int main(int argc, char** argv) {
    if (argc > 1 && std::string_view(argv[1]) == "--emit") {
        TimingLog log;
        sample(log);
        const auto text = log.pending();
        std::fwrite(text.data(), 1, text.size(), stdout);
        return 0;
    }
    // The run identifier: decimal seconds, a dash, eight hex digits.
    {
        TimingLog log;
        log.start(1797163200, 0x00a1b2c3U);
        CHECK(log.run() == "1797163200-00a1b2c3");
        log.start(-5, 0xffffffffU); // a clock before 1970 is clamped, not printed negative
        CHECK(log.run() == "0-ffffffff");
    }
    // A record: the fixed header, then the fields in call order, then "}\n".
    {
        TimingLog log;
        log.start(7, 1);
        auto first = log.record("launch");
        first.number("n", 0)
            .number("big", 18446744073709551615ULL)
            .flag("yes", true)
            .flag("no", false);
        CHECK(log.commit(first));
        auto second = log.record("quit");
        CHECK(log.commit(second));
        CHECK(log.pending() == "{\"v\":1,\"run\":\"7-00000001\",\"seq\":0,\"kind\":\"launch\","
                               "\"n\":0,\"big\":18446744073709551615,\"yes\":true,\"no\":false}\n"
                               "{\"v\":1,\"run\":\"7-00000001\",\"seq\":1,\"kind\":\"quit\"}\n");
        log.clear_pending();
        CHECK(log.pending().empty());
        CHECK(log.dropped() == 0);
        // A new run starts its numbering again.
        log.start(8, 2);
        auto again = log.record("launch");
        CHECK(log.commit(again));
        CHECK(log.pending().find("\"seq\":0") != std::string_view::npos);
    }
    // Text is escaped: quote, backslash, control characters and bytes over 0x7f.
    {
        TimingRecord record("r", 0, "k");
        constexpr char input[] = "a\"b\\c\n\x01\xe9";
        record.text("s", std::string_view(input, sizeof input - 1));
        CHECK(record.finish() ==
              "{\"v\":1,\"run\":\"r\",\"seq\":0,\"kind\":\"k\",\"s\":\"a\\\"b\\\\c\\u000a"
              "\\u0001\\u00e9\"}\n");
    }
    // A record too long for its buffer is never committed, and is never cut: it is dropped and
    // counted, and its seq is used up so the reader sees the gap.
    {
        TimingLog log;
        log.start(1, 1);
        auto huge = log.record("settle");
        const std::string filler(TimingRecord::kCapacity, 'x');
        huge.text("filler", filler);
        CHECK(huge.finish().empty());
        CHECK(!log.commit(huge));
        CHECK(log.dropped() == 1);
        CHECK(log.pending().empty());
        auto next = log.record("quit");
        CHECK(log.commit(next));
        CHECK(log.pending().find("\"seq\":1") != std::string_view::npos);
    }
    // A full queue drops whole lines; what is already queued stays intact.
    {
        TimingLog log;
        log.start(1, 1);
        const std::string filler(400, 'y');
        std::size_t queued = 0;
        for (int i = 0; i < 40; ++i) {
            auto record = log.record("settle");
            record.text("filler", filler);
            queued += log.commit(record) ? 1 : 0;
        }
        CHECK(queued > 0 && queued < 40);
        CHECK(log.dropped() == 40 - queued);
        CHECK(log.pending().size() <= TimingLog::kCapacity);
        CHECK(log.pending().back() == '\n');
        std::size_t lines = 0;
        for (const char c : log.pending())
            lines += c == '\n';
        CHECK(lines == queued);
    }
    // Regression: an unknown event during a refinement only refreshes the title. It once took the
    // settle time early and marked the refinement settled, so the real settle was never titled or
    // logged. Now the one real settle that follows is the only settle record, timed from the start.
    {
        TimingLog log;
        log.start(1, 1);
        SettleTimer settle;
        CHECK(!settle.pending());
        CHECK(!settle.settle(500)); // nothing to settle before any refinement
        settle.start(1000);
        settle.unknown_event(15); // at about 1200 ms, while refining (the front end's event path)
        CHECK(settle.pending());
        CHECK(settle.settled_ms() == 0);
        CHECK(settle.last_unknown() == 15 && settle.unknown_count() == 1);
        // The front end checks for the settle every turn once refinement is done and shown; only
        // the first check that finds it settles and writes a record.
        std::size_t records = 0;
        for (const std::uint64_t now : {3000U, 3016U, 3032U}) {
            if (settle.settle(now))
                records += log_settle_record(log, now, settle, {}) ? 1 : 0;
        }
        CHECK(records == 1);
        CHECK(!settle.pending());
        const auto text = log.pending();
        std::size_t settles = 0;
        for (auto at = text.find("\"kind\":\"settle\""); at != std::string_view::npos;
             at = text.find("\"kind\":\"settle\"", at + 1))
            ++settles;
        CHECK(settles == 1);
        CHECK(text.find("\"t_ms\":3000,\"settle_ms\":2000,") != std::string_view::npos);
        CHECK(text.find("\"unknown_events\":1}") != std::string_view::npos);
        // An unknown event after the settle changes neither the time nor the settled state.
        settle.unknown_event(16);
        CHECK(!settle.pending() && settle.settled_ms() == 2000 && settle.unknown_count() == 2);
        // The next refinement settles again, once, timed from its own start.
        settle.start(5000);
        CHECK(settle.settle(5400) && settle.settled_ms() == 400);
        CHECK(!settle.settle(5500) && settle.settled_ms() == 400);
    }
    // The sample session used by the report test is three kinds, in order, with nothing dropped.
    {
        TimingLog log;
        sample(log);
        CHECK(log.dropped() == 0);
        CHECK(log.pending().find("\"kind\":\"launch\"") <
              log.pending().find("\"kind\":\"settle\""));
        CHECK(log.pending().find("\"seq\":3,\"kind\":\"quit\"") != std::string_view::npos);
    }
    return TEST_MAIN_RESULT();
}
