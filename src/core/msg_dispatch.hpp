// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
#pragma once

#include "globe/app.hpp"

#include <cstddef>
#include <variant>

namespace globe::detail {

// Instantiate the handler for every Msg alternative. Use direct tag checks so small builds do
// not need a table of visitor functions. A valueless Msg does not invoke the handler.
template <std::size_t Index = 0, typename Handler>
void dispatch_message(const Msg& msg, const Handler& handle) {
    if (const auto* message = std::get_if<Index>(&msg)) {
        handle(*message);
    } else if constexpr (Index + 1 < std::variant_size_v<Msg>) {
        dispatch_message<Index + 1>(msg, handle);
    }
}

} // namespace globe::detail
