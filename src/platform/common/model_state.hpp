// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// Where a replayed session has got to, as one line of text (#381): which way the globe faces, how
// large it is, what is selected, the look and the layers. A Classic timing build logs it at every
// wait and X11 prints it with --stats, so one trace can be checked for the same outcome in both,
// against what tests/replay_outcome.cpp works out on the host.
//
//   facing X Y Z up X Y Z radius R selected none|country N|place N look map|relief
//   graticule on|off borders on|off
//
// Vectors rather than latitude and heading, which jump at the poles. Six decimals; compare numbers
// with a tolerance, because compilers and processors round differently.
#pragma once
#include "globe/app.hpp"
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string_view>
namespace globe {

class ModelState {
  public:
    explicit ModelState(const Model& model) {
        const Camera& camera = model.camera;
        put("facing");
        vector(camera.forward);
        put(" up");
        vector(camera.up);
        put(" radius");
        decimal(camera.radius_px);
        put(" selected ");
        switch (model.selection.kind) {
        case Selection::Kind::Nothing:
            put("none");
            break;
        case Selection::Kind::Country:
            put("country ");
            digits(model.selection.index, 1);
            break;
        case Selection::Kind::Place:
            put("place ");
            digits(model.selection.index, 1);
            break;
        }
        put(model.terrain_style == TerrainStyle::Map ? " look map" : " look relief");
        put(model.layers.graticule ? " graticule on" : " graticule off");
        put(model.layers.borders ? " borders on" : " borders off");
    }
    std::string_view text() const { return {text_.data(), size_}; }

  private:
    void vector(Vec3 v) {
        decimal(v.x);
        decimal(v.y);
        decimal(v.z);
    }
    // By hand: Retro68's printf cannot be relied on for 64-bit values (docs/toolchain.md).
    void decimal(double value) {
        put(value < 0 ? " -" : " ");
        // Not lround: a long is 32 bits on PowerPC.
        const auto millionths =
            static_cast<std::uint64_t>(std::floor(std::fabs(value) * 1e6 + 0.5));
        digits(millionths / 1000000U, 1);
        put(".");
        digits(millionths % 1000000U, 6);
    }
    void digits(std::uint64_t value, std::size_t at_least) {
        std::array<char, 20> reversed{};
        std::size_t n = 0;
        do {
            reversed[n++] = static_cast<char>('0' + value % 10U);
            value /= 10U;
        } while (value != 0 || n < at_least);
        while (n != 0)
            put({&reversed[--n], 1});
    }
    void put(std::string_view s) {
        for (const char c : s)
            if (size_ < text_.size())
                text_[size_++] = c;
    }
    // Six vector parts of at most 10 characters, a radius of at most 27 and the words: under 240.
    std::array<char, 256> text_{};
    std::size_t size_ = 0;
};

} // namespace globe
