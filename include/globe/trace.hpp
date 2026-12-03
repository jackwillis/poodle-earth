// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// One-line text form of a Msg, for recorded sessions and scripted benchmark input.
//
//   down TIME X Y | move TIME X Y | up TIME | wheel TIME STEPS | key TIME NAME
//   style TIME | tick TIME | refined GENERATION LEVEL | elevation LEVEL WIDTH HEIGHT
//   resize W H | expose | picked none | picked country INDEX | picked place INDEX
//
// Blank lines and lines starting with '#' are comments. Tokens are separated by spaces or tabs
// (no quoting); a line has at most 6 tokens and kTraceMaxLine (200) bytes. Numbers are written
// with enough digits to round-trip exactly. `key` and `style` both parse to CommandIssued;
// `style TIME` is accepted as input and formatted as `key TIME style`. `refined` carries
// RefinementFinished. `picked` carries PickResolved: ids only, INDEX is a row index 0..4294967295
// (`none` has no index and always parses as index 0). SetPreferences has no verb. There is no
// `order` verb: it was removed and is rejected.
//
// PROPOSED RULE (pending owner decision on #309, not yet binding): trace lines carry
// identifiers, status codes and coordinates, never display text such as place names.
#pragma once

#include <cstddef>
#include <optional>
#include <string_view>

#include "globe/app.hpp"

namespace globe {

// Parses one line. Returns nullopt for comments, blank lines and anything malformed (unknown
// verb, missing or extra fields, non-finite or out-of-range numbers). Lines longer than
// kTraceMaxLine bytes or with more than 6 tokens are rejected.
std::optional<Msg> parse_message(std::string_view line);

// Longest line parse_message accepts, in bytes (excluding any newline or NUL).
inline constexpr std::size_t kTraceMaxLine = 200;

// Writes the line form (without newline) and a terminating NUL into buf. Returns the length, or
// 0 if capacity is too small or the message has no trace form (SetPreferences). Output plus NUL
// must fit capacity, so a buffer of kTraceMaxLine + 1 holds any line parse_message accepts.
std::size_t format_message(const Msg& msg, char* buf, std::size_t capacity);

const char* command_name(Command key);

} // namespace globe
