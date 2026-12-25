// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// Strict trace loading (#274): comments and blank lines are ignored, every verb is a message, and
// anything malformed is invalid and stops a strict load at its exact line.
#include "check.hpp"
#include "trace_script.hpp"
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using namespace globe;

namespace {
TraceLineKind kind(std::string_view line) {
    return classify_trace_line(line).kind;
}
} // namespace

int main(int argc, char** argv) {
    // Ignored: blank, separator-only and comment lines, including indented and over-long ones.
    for (const char* line : {"", " ", "\t", "\r", " \t\r ", "#", "# a comment", "   # indented",
                             "\t#tab", "#order 1 rows"})
        CHECK(kind(line) == TraceLineKind::ignored);
    CHECK(kind(std::string(kTraceMaxLine + 50, '#')) == TraceLineKind::ignored);

    // Every supported verb is a message, and the message is the one parse_message gives.
    std::vector<std::string> valid = {"down 1 2.5 3",
                                      "move 2 -4 5e-3",
                                      "up 3",
                                      "wheel 4 -2",
                                      "style 5",
                                      "tick 6",
                                      "refined 7 1",
                                      "elevation 1 360 180",
                                      "resize 640 480",
                                      "expose",
                                      "picked none",
                                      "show night on",
                                      "show measure off",
                                      "show country_names off",
                                      "show city_names on",
                                      "picked country 0",
                                      "picked place 4294967295",
                                      "  tick 8  \r"};
    for (int k = 0; k <= static_cast<int>(Command::Quit); ++k)
        valid.push_back(std::string("key 9 ") + command_name(static_cast<Command>(k)));
    for (const auto& line : valid) {
        const TraceLine parsed = classify_trace_line(line);
        const auto direct = parse_message(line);
        CHECK(parsed.kind == TraceLineKind::message);
        CHECK(parsed.msg.has_value() && direct.has_value());
        if (parsed.msg && direct)
            CHECK(parsed.msg->index() == direct->index());
    }

    // Invalid: unknown tokens, wrong arity, bad times, bad coordinates, limits.
    const std::vector<std::string> invalid = {"bogus 1",
                                              "order 1 rows",
                                              "tik 1",
                                              "key 1 no_such_command",
                                              "tick",
                                              "tick 1 2",
                                              "down 1 2",
                                              "up",
                                              "wheel 1",
                                              "expose now",
                                              "picked",
                                              "show",
                                              "show night",
                                              "show night 1",
                                              "show help on",
                                              "show night on on",
                                              "picked country",
                                              "tick -1",
                                              "tick abc",
                                              "tick 1.5",
                                              "down x 2 3",
                                              "down 1 nan 3",
                                              "down 1 2 inf",
                                              "move 1 2 three",
                                              "style -1",
                                              "style 30 extra",
                                              "picked country -1",
                                              "down 1 2 3 4 5 6",
                                              "a b c d e f g",
                                              std::string(kTraceMaxLine + 1 - 6, ' ') + "tick 1",
                                              std::string("tick 1\0", 7)};
    for (const auto& line : invalid) {
        CHECK(kind(line) == TraceLineKind::invalid);
        CHECK(!parse_message(line)); // the classifier never accepts what the parser rejects
    }

    // Lenient loading keeps the historical behaviour: invalid lines are skipped and counted.
    const std::string text = "# fixture\ntick 1\n\ntik 2\ntick 3\n";
    std::vector<Msg> lenient;
    const TraceLoad loose = load_trace(text, lenient, false);
    CHECK(loose.ok && loose.skipped == 1 && lenient.size() == 2);

    // Strict loading stops at the exact 1-based line and names it.
    std::vector<Msg> strict;
    const TraceLoad tight = load_trace(text, strict, true);
    CHECK(!tight.ok && tight.bad_line == 4 && tight.bad_text == "tik 2");
    CHECK(strict.size() == 1); // only the lines before the bad one were read
    std::vector<Msg> last_line;
    const TraceLoad unterminated = load_trace("tick 1\ntick 2\nmove 3 4", last_line, true);
    CHECK(!unterminated.ok && unterminated.bad_line == 3 && unterminated.bad_text == "move 3 4");
    std::vector<Msg> crlf;
    CHECK(load_trace("tick 1\r\n# c\r\ntick 2\r\n", crlf, true).ok && crlf.size() == 2);
    std::vector<Msg> empty;
    CHECK(load_trace("", empty, true).ok && empty.empty());

    // Every committed trace fixture loads strictly, so turning strict mode on in CI drops nothing.
    if (argc > 1) {
        std::size_t fixtures = 0;
        for (const auto& entry :
             std::filesystem::directory_iterator(std::string(argv[1]) + "/tests/data")) {
            if (entry.path().extension() != ".txt")
                continue;
            std::ifstream in(entry.path(), std::ios::binary);
            const std::string body((std::istreambuf_iterator<char>(in)),
                                   std::istreambuf_iterator<char>());
            std::vector<Msg> msgs;
            const TraceLoad load = load_trace(body, msgs, true);
            if (!load.ok)
                std::fprintf(stderr, "%s:%zu: %.*s\n", entry.path().c_str(), load.bad_line,
                             static_cast<int>(load.bad_text.size()), load.bad_text.data());
            CHECK(load.ok && !msgs.empty());
            ++fixtures;
        }
        CHECK(fixtures >= 5);
    }
    return TEST_MAIN_RESULT();
}
