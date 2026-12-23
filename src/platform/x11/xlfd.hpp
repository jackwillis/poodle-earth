// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
#pragma once

#include <string>
#include <string_view>

namespace globe {

// The XLFD pattern for a core font family in one face and pixel size. `fixed` is a server alias,
// not an XLFD name, and has no bold face.
inline std::string xlfd_pattern(std::string_view family, bool bold, int pixels) {
    if (family == "fixed")
        return "fixed";
    std::string name = "-*-";
    name += family;
    name += bold ? "-bold" : "-medium";
    name += "-r-normal--";
    name += std::to_string(pixels);
    name += "-*-*-*-*-*-iso8859-1";
    return name;
}

} // namespace globe
