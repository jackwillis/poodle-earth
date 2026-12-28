// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
#include "globe/trace.hpp"
#include "globe/elevation.hpp"
#include "msg_dispatch.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <type_traits>
#include <variant>

namespace globe {

namespace {

constexpr std::size_t kMaxTokens = 6;

struct CommandEntry {
    const char* name;
    Command command;
};

constexpr CommandEntry kCommands[] = {
    {"left", Command::Left},
    {"right", Command::Right},
    {"up", Command::Up},
    {"down", Command::Down},
    {"zoom_in", Command::ZoomIn},
    {"zoom_out", Command::ZoomOut},
    {"reset", Command::Reset},
    {"toggle_graticule", Command::ToggleGraticule},
    {"toggle_borders", Command::ToggleBorders},
    {"align_north", Command::AlignNorth},
    {"toggle_drag_mode", Command::ToggleDragMode},
    {"quit", Command::Quit},
    {"style", Command::CycleStyle},
};

struct ShownEntry {
    const char* name;
    Shown which;
};
constexpr ShownEntry kShown[] = {{"night", Shown::Night},
                                 {"measure", Shown::Measure},
                                 {"country_names", Shown::CountryNames},
                                 {"city_names", Shown::CityNames},
                                 {"find", Shown::Find},
                                 {"information", Shown::Information},
                                 {"controls", Shown::Controls}};

struct FilterEntry {
    const char* name;
    FindFilter filter;
};
constexpr FilterEntry kFilters[] = {
    {"all", FindFilter::All}, {"countries", FindFilter::Countries}, {"cities", FindFilter::Cities}};

// Splits a NUL-terminated copy of the line in place; returns the token count, or kMaxTokens + 1
// if there are too many.
std::size_t tokenize(char* s, char* tokens[kMaxTokens]) {
    std::size_t n = 0;
    while (*s != '\0') {
        while (*s == ' ' || *s == '\t' || *s == '\r') {
            *s++ = '\0';
        }
        if (*s == '\0') {
            break;
        }
        if (n == kMaxTokens) {
            return kMaxTokens + 1;
        }
        tokens[n++] = s;
        while (*s != '\0' && *s != ' ' && *s != '\t' && *s != '\r') {
            ++s;
        }
    }
    return n;
}

bool parse_u64(const char* s, std::uint64_t& out) {
    if (*s < '0' || *s > '9') {
        return false;
    }
    char* end = nullptr;
    const unsigned long long v = std::strtoull(s, &end, 10);
    if (*end != '\0' || v > (1ULL << 53)) {
        return false;
    }
    out = v;
    return true;
}

bool parse_int(const char* s, int lo, int hi, int& out) {
    char* end = nullptr;
    if (*s == '\0') {
        return false;
    }
    const long v = std::strtol(s, &end, 10);
    if (*end != '\0' || v < lo || v > hi) {
        return false;
    }
    out = static_cast<int>(v);
    return true;
}

// Find text as one token: a space is %20 and a percent sign %25, so 64 characters take at most 192.
// Any %XX of a printable character is accepted. Text that would be cut or dropped is refused.
bool parse_text(const char* s, FindText& out) {
    const auto hex = [](char c) {
        return c >= '0' && c <= '9'   ? c - '0'
               : c >= 'A' && c <= 'F' ? c - 'A' + 10
               : c >= 'a' && c <= 'f' ? c - 'a' + 10
                                      : -1;
    };
    for (; *s != '\0'; ++s) {
        char c = *s;
        if (c == '%') {
            const int high = hex(s[1]);
            const int low = high < 0 ? -1 : hex(s[2]);
            if (low < 0)
                return false;
            c = static_cast<char>(high * 16 + low);
            s += 2;
        }
        if (!out.append(c))
            return false;
    }
    return true;
}

// "country N" or "place N".
bool parse_selection(const char* kind, const char* index, Selection& out) {
    const bool country = std::strcmp(kind, "country") == 0;
    std::uint64_t value = 0;
    if ((!country && std::strcmp(kind, "place") != 0) || !parse_u64(index, value) ||
        value > UINT32_MAX)
        return false;
    out = {country ? Selection::Kind::Country : Selection::Kind::Place,
           static_cast<std::uint32_t>(value)};
    return true;
}

bool parse_double(const char* s, double& out) {
    char* end = nullptr;
    if (*s == '\0') {
        return false;
    }
    const double v = std::strtod(s, &end);
    if (*end != '\0' || !std::isfinite(v)) {
        return false;
    }
    out = v;
    return true;
}

// Retro68's printf has no %ll (see docs/toolchain.md), so 64-bit values are written by hand.
// Doubles still use "%.17g" through snprintf; that conversion is plain C89.
class Writer {
  public:
    Writer(char* buf, std::size_t cap) : buf_(buf), cap_(cap) {}

    void token(const char* s) {
        if (++tokens_ > kMaxTokens) {
            ok_ = false;
            return;
        }
        if (tokens_ > 1)
            append(" ");
        append(s);
    }

    void u64(std::uint64_t v) {
        char digits[24];
        std::size_t n = 0;
        do {
            digits[n++] = static_cast<char>('0' + static_cast<int>(v % 10U));
            v /= 10U;
        } while (v != 0);
        char out[24];
        for (std::size_t i = 0; i < n; ++i) {
            out[i] = digits[n - 1 - i];
        }
        out[n] = '\0';
        token(out);
    }

    void integer(int v) { formatted("%d", v); }
    void real(double v) { formatted("%.17g", v); }

    // Terminates the buffer; returns the length, or 0 if anything did not fit.
    std::size_t finish() {
        if (!ok_ || len_ >= cap_) {
            buf_[0] = '\0';
            return 0;
        }
        buf_[len_] = '\0';
        return len_;
    }

  private:
    void append(const char* s) {
        const std::size_t n = std::strlen(s);
        if (!ok_ || len_ + n >= cap_) {
            ok_ = false;
            return;
        }
        std::memcpy(buf_ + len_, s, n);
        len_ += n;
    }

    template <typename T> void formatted(const char* fmt, T v) {
        char tmp[40];
        const int n = std::snprintf(tmp, sizeof tmp, fmt, v);
        if (n < 0 || static_cast<std::size_t>(n) >= sizeof tmp) {
            ok_ = false;
            return;
        }
        token(tmp);
    }

    char* buf_;
    std::size_t cap_;
    std::size_t len_ = 0;
    std::size_t tokens_ = 0;
    bool ok_ = true;
};

} // namespace

const char* command_name(Command command) {
    for (const CommandEntry& e : kCommands) {
        if (e.command == command) {
            return e.name;
        }
    }
    return "?";
}

TraceLine classify_trace_line(std::string_view line) {
    std::size_t i = 0;
    while (i < line.size() && (line[i] == ' ' || line[i] == '\t' || line[i] == '\r'))
        ++i;
    if (i == line.size() || line[i] == '#')
        return TraceLine{TraceLineKind::ignored, std::nullopt};
    if (auto msg = parse_message(line))
        return TraceLine{TraceLineKind::message, msg};
    return TraceLine{TraceLineKind::invalid, std::nullopt};
}

std::optional<Msg> parse_message(std::string_view line) {
    if (line.empty() || line.size() > kTraceMaxLine) {
        return std::nullopt;
    }
    char buf[kTraceMaxLine + 1];
    std::memcpy(buf, line.data(), line.size());
    buf[line.size()] = '\0';
    if (std::memchr(buf, '\0', line.size()) != nullptr) {
        return std::nullopt; // embedded NUL
    }
    char* tok[kMaxTokens];
    const std::size_t n = tokenize(buf, tok);
    if (n == 0 || n > kMaxTokens || tok[0][0] == '#') {
        return std::nullopt;
    }
    const std::string_view verb = tok[0];
    std::uint64_t t = 0;
    if ((verb == "down" || verb == "move") && n == 4) {
        double x = 0.0;
        double y = 0.0;
        if (parse_u64(tok[1], t) && parse_double(tok[2], x) && parse_double(tok[3], y)) {
            if (verb == "down") {
                return Msg{PointerDown{t, x, y}};
            }
            return Msg{PointerMove{t, x, y}};
        }
    } else if (verb == "style" && n == 2 && parse_u64(tok[1], t)) {
        return Msg{CommandIssued{t, Command::CycleStyle}};
    } else if (verb == "tick" && n == 2) {
        if (parse_u64(tok[1], t)) {
            return Msg{Tick{t}};
        }
    } else if (verb == "up" && n == 2) {
        if (parse_u64(tok[1], t)) {
            return Msg{PointerUp{t}};
        }
    } else if (verb == "wheel" && n == 3) {
        int steps = 0;
        if (parse_u64(tok[1], t) && parse_int(tok[2], -1000000, 1000000, steps)) {
            return Msg{Wheel{t, steps}};
        }
    } else if (verb == "key" && n == 3) {
        if (parse_u64(tok[1], t)) {
            for (const CommandEntry& e : kCommands) {
                if (std::strcmp(tok[2], e.name) == 0) {
                    return Msg{CommandIssued{t, e.command}};
                }
            }
        }
    } else if (verb == "refined" && n == 3) {
        int level = 0;
        if (parse_u64(tok[1], t) && parse_int(tok[2], 0, kElevationLevels - 1, level))
            return Msg{RefinementFinished{t, static_cast<unsigned>(level)}};
    } else if (verb == "elevation" && n == 4) {
        int level = 0, width = 0, height = 0;
        if (parse_int(tok[1], 0, static_cast<int>(kElevationLevels) - 1, level) &&
            parse_int(tok[2], 1, 32768, width) && parse_int(tok[3], 1, 16384, height) &&
            width == 2 * height &&
            static_cast<std::uint64_t>(width) * static_cast<unsigned>(height) <=
                static_cast<std::uint64_t>(kElevationMaxCells))
            return Msg{RegisterElevation{static_cast<unsigned>(level),
                                         static_cast<std::uint32_t>(width),
                                         static_cast<std::uint32_t>(height)}};
    } else if (verb == "resize" && n == 3) {
        int w = 0;
        int h = 0;
        if (parse_int(tok[1], 1, kMaxViewportDimension, w) &&
            parse_int(tok[2], 1, kMaxViewportDimension, h)) {
            return Msg{Resize{w, h}};
        }
    } else if (verb == "picked" && n == 2 && std::strcmp(tok[1], "none") == 0) {
        return Msg{PickResolved{}};
    } else if (verb == "picked" && n == 3) {
        const bool country = std::strcmp(tok[1], "country") == 0;
        if ((country || std::strcmp(tok[1], "place") == 0) && parse_u64(tok[2], t) &&
            t <= UINT32_MAX) {
            return Msg{PickResolved{{country ? Selection::Kind::Country : Selection::Kind::Place,
                                     static_cast<std::uint32_t>(t)}}};
        }
    } else if (verb == "found" && n == 6) {
        const bool country = std::strcmp(tok[2], "country") == 0;
        double lat = 0.0;
        double lon = 0.0;
        std::uint64_t index = 0;
        if (parse_u64(tok[1], t) && (country || std::strcmp(tok[2], "place") == 0) &&
            parse_u64(tok[3], index) && index <= UINT32_MAX && parse_double(tok[4], lat) &&
            parse_double(tok[5], lon)) {
            return Msg{FindChosen{t,
                                  {country ? Selection::Kind::Country : Selection::Kind::Place,
                                   static_cast<std::uint32_t>(index)},
                                  {lat, lon}}};
        }
    } else if (verb == "show" && n == 3) {
        const bool on = std::strcmp(tok[2], "on") == 0;
        if (on || std::strcmp(tok[2], "off") == 0) {
            for (const auto& e : kShown)
                if (std::strcmp(tok[1], e.name) == 0)
                    return Msg{SetShown{e.which, on}};
        }
    } else if (verb == "settled" && n == 5 && std::strcmp(tok[1], "information") == 0 &&
               parse_u64(tok[2], t) && t <= UINT32_MAX) {
        const bool wanted = std::strcmp(tok[3], "on") == 0;
        const bool accepted = std::strcmp(tok[4], "accepted") == 0;
        if ((wanted || std::strcmp(tok[3], "off") == 0) &&
            (accepted || std::strcmp(tok[4], "refused") == 0))
            return Msg{InformationSettled{static_cast<std::uint32_t>(t), wanted, accepted}};
    } else if (verb == "query" && n <= 2) {
        FindText text;
        if (n == 1 || parse_text(tok[1], text))
            return Msg{SetFindText{text}};
    } else if (verb == "filter" && n == 2) {
        for (const auto& e : kFilters)
            if (std::strcmp(tok[1], e.name) == 0)
                return Msg{SetFindFilter{e.filter}};
    } else if (verb == "highlight" && (n == 3 || n == 4) && parse_u64(tok[1], t) &&
               t <= UINT32_MAX) {
        Selection selection;
        if (n == 3 ? std::strcmp(tok[2], "none") == 0 : parse_selection(tok[2], tok[3], selection))
            return Msg{HighlightFound{static_cast<std::uint32_t>(t), selection}};
    } else if (verb == "expose" && n == 1) {
        return Msg{Repaint{}};
    }
    return std::nullopt;
}

namespace {

template <typename Message> bool format_tokens(Writer& w, const Message& message) {
    if constexpr (std::is_same_v<Message, PointerDown>) {
        w.token("down");
        w.u64(message.time_ms);
        w.real(message.x);
        w.real(message.y);
    } else if constexpr (std::is_same_v<Message, PointerMove>) {
        w.token("move");
        w.u64(message.time_ms);
        w.real(message.x);
        w.real(message.y);
    } else if constexpr (std::is_same_v<Message, PointerUp>) {
        w.token("up");
        w.u64(message.time_ms);
    } else if constexpr (std::is_same_v<Message, Wheel>) {
        w.token("wheel");
        w.u64(message.time_ms);
        w.integer(message.steps);
    } else if constexpr (std::is_same_v<Message, CommandIssued>) {
        w.token("key");
        w.u64(message.time_ms);
        w.token(command_name(message.command));
    } else if constexpr (std::is_same_v<Message, Tick>) {
        w.token("tick");
        w.u64(message.time_ms);
    } else if constexpr (std::is_same_v<Message, RefinementFinished>) {
        w.token("refined");
        w.u64(message.generation);
        w.u64(message.level);
    } else if constexpr (std::is_same_v<Message, RegisterElevation>) {
        w.token("elevation");
        w.u64(message.level);
        w.u64(message.width);
        w.u64(message.height);
    } else if constexpr (std::is_same_v<Message, Resize>) {
        w.token("resize");
        w.integer(message.width);
        w.integer(message.height);
    } else if constexpr (std::is_same_v<Message, Repaint>) {
        w.token("expose");
    } else if constexpr (std::is_same_v<Message, PickResolved>) {
        // Nothing carries no index: it formats (and parses back) as index 0.
        switch (message.selection.kind) {
        case Selection::Kind::Nothing:
            w.token("picked");
            w.token("none");
            break;
        case Selection::Kind::Country:
            w.token("picked");
            w.token("country");
            w.u64(message.selection.index);
            break;
        case Selection::Kind::Place:
            w.token("picked");
            w.token("place");
            w.u64(message.selection.index);
            break;
        }
    } else if constexpr (std::is_same_v<Message, FindChosen>) {
        // A chosen result is a country or a place; Nothing has no form.
        if (message.selection.kind == Selection::Kind::Nothing)
            return false;
        w.token("found");
        w.u64(message.time_ms);
        w.token(message.selection.kind == Selection::Kind::Country ? "country" : "place");
        w.u64(message.selection.index);
        w.real(message.anchor.lat_deg);
        w.real(message.anchor.lon_deg);
    } else if constexpr (std::is_same_v<Message, SetShown>) {
        w.token("show");
        for (const auto& e : kShown)
            if (e.which == message.which)
                w.token(e.name);
        w.token(message.on ? "on" : "off");
    } else if constexpr (std::is_same_v<Message, InformationSettled>) {
        w.token("settled");
        w.token("information");
        w.u64(message.request);
        w.token(message.wanted ? "on" : "off");
        w.token(message.accepted ? "accepted" : "refused");
    } else if constexpr (std::is_same_v<Message, SetFindText>) {
        w.token("query");
        char text[3 * kFindQueryMax + 1];
        std::size_t n = 0;
        for (const char c : message.text.view()) {
            if (c == ' ' || c == '%') {
                text[n++] = '%';
                text[n++] = '2';
                text[n++] = c == ' ' ? '0' : '5';
            } else
                text[n++] = c;
        }
        text[n] = '\0';
        if (n != 0)
            w.token(text);
    } else if constexpr (std::is_same_v<Message, SetFindFilter>) {
        w.token("filter");
        for (const auto& e : kFilters)
            if (e.filter == message.filter)
                w.token(e.name);
    } else if constexpr (std::is_same_v<Message, HighlightFound>) {
        w.token("highlight");
        w.u64(message.revision);
        if (message.selection.kind == Selection::Kind::Nothing) {
            w.token("none");
        } else {
            w.token(message.selection.kind == Selection::Kind::Country ? "country" : "place");
            w.u64(message.selection.index);
        }
    } else if constexpr (std::is_same_v<Message, SetPreferences>) {
        return false; // SetPreferences has no trace verb
    } else {
        static_assert(!std::is_same_v<Message, Message>, "Unhandled Msg in format_message()");
    }
    return true;
}

} // namespace

std::size_t format_message(const Msg& msg, char* buf, std::size_t capacity) {
    if (buf == nullptr || capacity == 0) {
        return 0;
    }
    Writer w(buf, std::min(capacity, kTraceMaxLine + 1));
    bool formatted = false;
    detail::dispatch_message(msg,
                             [&](const auto& message) { formatted = format_tokens(w, message); });
    if (!formatted)
        return 0;
    return w.finish();
}

} // namespace globe
