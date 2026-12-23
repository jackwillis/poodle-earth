// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// Loads a trace file's text into messages for X11 --script and globe-bench (#274). Lenient
// loading, the default, keeps the historical behaviour: a line parse_message rejects is skipped.
// Strict loading stops at the first invalid line and reports its 1-based number, so a typo in a
// CI fixture fails instead of silently replaying fewer events.
#pragma once
#include "globe/trace.hpp"
#include <cstddef>
#include <string_view>
#include <vector>
namespace globe {
struct TraceLoad {
    bool ok = true;
    std::size_t bad_line = 0;  // 1-based; set when !ok
    std::string_view bad_text; // the offending line, a view into the loaded text
    std::size_t skipped = 0;   // invalid lines skipped by lenient loading
};
inline TraceLoad load_trace(std::string_view text, std::vector<Msg>& out, bool strict) {
    TraceLoad result;
    std::size_t pos = 0;
    std::size_t number = 0;
    while (pos < text.size()) {
        std::size_t end = text.find('\n', pos);
        if (end == std::string_view::npos)
            end = text.size();
        ++number;
        const std::string_view line = text.substr(pos, end - pos);
        const TraceLine parsed = classify_trace_line(line);
        if (parsed.msg) { // exactly when parsed.kind is message
            out.push_back(*parsed.msg);
        } else if (parsed.kind == TraceLineKind::invalid) {
            if (strict) {
                result.ok = false;
                result.bad_line = number;
                result.bad_text = line;
                return result;
            }
            ++result.skipped;
        }
        pos = end + 1;
    }
    return result;
}
} // namespace globe
