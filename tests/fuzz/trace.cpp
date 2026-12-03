// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
#include "globe/trace.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string_view>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    // A backed empty view is valid even when the fuzzer provides a null input pointer.
    const auto input = size == 0 ? std::string_view{""}
                                 : std::string_view{reinterpret_cast<const char*>(data), size};
    const auto message = globe::parse_message(input);
    if (message) {
        std::array<char, globe::kTraceMaxLine + 1> first{};
        std::array<char, globe::kTraceMaxLine + 1> second{};
        const auto length = globe::format_message(*message, first.data(), first.size());
        // A parsed message has a trace representation. Its canonical spelling must be stable.
        if (length == 0 || length > globe::kTraceMaxLine) {
            std::abort();
        }
        const auto reparsed = globe::parse_message({first.data(), length});
        if (!reparsed || globe::format_message(*reparsed, second.data(), second.size()) != length ||
            std::string_view{first.data(), length} != std::string_view{second.data(), length}) {
            std::abort();
        }
    }
    return 0;
}
