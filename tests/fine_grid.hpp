// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// A made-up fine elevation grid: the embedded 1 degree one enlarged, with fixed small variations so
// that neighbors differ and coasts are ragged. For exactness and cost, not for looking at.
#pragma once
#include "globe/crc32.hpp"
#include "globe/elevation.hpp"
#include "globe/embedded_elevation.hpp"
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>
namespace globe {
inline std::vector<std::uint8_t> fine_grid(std::uint32_t width, std::uint32_t height) {
    const auto coarse = Elevation::parse(kEmbeddedElevationData, kEmbeddedElevationSize);
    std::vector<std::uint8_t> out(kElevationCellsOffset + static_cast<std::size_t>(width) * height);
    std::memcpy(out.data(), kEmbeddedElevationData, kElevationCellsOffset);
    const auto put = [&out](std::size_t at, std::uint32_t v) {
        for (unsigned i = 0; i < 4; ++i)
            out[at + i] = static_cast<std::uint8_t>(v >> (8 * i));
    };
    put(8, width);
    put(12, height);
    for (std::uint32_t y = 0; y < height; ++y)
        for (std::uint32_t x = 0; x < width; ++x) {
            const int from = coarse->cells()[static_cast<std::size_t>(y * 180ULL / height) * 360 +
                                             x * 360ULL / width];
            const std::uint32_t mix = (x * 2654435761U) ^ (y * 2246822519U);
            out[kElevationCellsOffset + static_cast<std::size_t>(y) * width + x] =
                static_cast<std::uint8_t>(
                    std::clamp(from + static_cast<int>((mix >> 13) % 13) - 6, 0, 255));
        }
    put(36, crc32_extend(crc32(out.data(), 36), out.data() + 40, out.size() - 40));
    return out;
}
} // namespace globe
