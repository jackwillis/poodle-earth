// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// One-line text form of a Msg, for recorded sessions and scripted benchmark input.
//
//   down TIME X Y | move TIME X Y | up TIME | wheel TIME STEPS | key TIME NAME
//   style TIME | tick TIME | refined GENERATION LEVEL | elevation LEVEL WIDTH HEIGHT
//   resize W H | expose | picked none | picked country INDEX | picked place INDEX
//   found TIME country|place INDEX LAT LON
//   show night|measure|country_names|city_names|find|information|controls on|off
//   settled information REQUEST on|off accepted|refused
//   query [TEXT] | filter all|countries|cities | highlight REVISION none
//   highlight REVISION country|place INDEX
//
// Blank lines and lines starting with '#' are comments. Tokens are separated by spaces, tabs,
// or carriage returns (no quoting); a line has at most 6 tokens and kTraceMaxLine (200) bytes.
// Numbers are written with enough digits to round-trip exactly. `key` and `style` both parse to
// CommandIssued; `style TIME` is accepted as input and formatted as `key TIME style`. `refined`
// carries RefinementFinished. `picked` carries PickResolved. INDEX is a row index in
// 0..4294967295. `picked none` has no index and parses as index 0. `found` carries FindChosen
// (#393): the chosen row and the anchor the front end resolved; a FindChosen of Nothing has no
// form. `settled` carries InformationSettled: what the front end answered to which request. `query`
// carries SetFindText: the whole text, a space as %20 and a percent sign as %25, or no TEXT when it
// is empty. SetPreferences has no verb. There is no `order` verb: it was removed and is rejected.
//
// Trace lines carry identifiers, status codes and coordinates. Display text such as place
// names comes from the catalog at replay time and never determines replay identity.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

#include "globe/app.hpp"

namespace globe {

// Parses one line. Returns nullopt for comments, blank lines and anything malformed (unknown
// verb, missing or extra fields, non-finite or out-of-range numbers). Lines longer than
// kTraceMaxLine bytes or with more than 6 tokens are rejected.
std::optional<Msg> parse_message(std::string_view line);

// What one trace line is. A replay that must not lose events (CI fixtures) treats `invalid` as an
// error; parse_message alone cannot tell it apart from a comment.
enum class TraceLineKind : std::uint8_t {
    ignored, // blank (only spaces, tabs, carriage returns) or a first token starting with '#'
    message, // parse_message accepts it
    invalid, // anything else, including over-long or over-tokened lines
};
struct TraceLine {
    TraceLineKind kind;
    std::optional<Msg> msg; // set exactly when kind is message
};
TraceLine classify_trace_line(std::string_view line);

// Longest line parse_message accepts, in bytes (excluding any newline or NUL).
inline constexpr std::size_t kTraceMaxLine = 200;

// Writes the line form (without newline) and a terminating NUL into buf. Returns the length, or
// 0 if capacity is too small or the message has no trace form (SetPreferences). Output plus NUL
// must fit capacity and the same byte and token limits as parse_message, so a buffer of
// kTraceMaxLine + 1 holds any line parse_message accepts.
std::size_t format_message(const Msg& msg, char* buf, std::size_t capacity);

const char* command_name(Command key);

} // namespace globe
