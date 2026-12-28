// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// Experiment, off by default (#25): a coarse colored globe to show under the lines while the view
// moves. A small texture of finished colors is averaged from the embedded elevation and class grids
// once. A frame then samples it by the inverse orthographic projection, in 32-bit integer
// arithmetic: per sample three multiplies, one divide and four table reads; no trigonometry, no
// floating point and no allocation. Texture size (geographic detail) and sample step (how many
// screen pixels share one sample) are separate settings.
#pragma once
#include "globe/elevation.hpp"
#include "globe/framebuffer.hpp"
#include "globe/landclasses.hpp"
#include "globe/projection.hpp"
#include "globe/terrain_style.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
namespace globe {
constexpr int kMaxMovingStep = 8;
class MovingGlobe {
  public:
    // A whole-world grid only, and a texture whose sides divide the grid's (360x180, 180x90, 90x45
    // or 36x18 for the 1 degree grid). Holds one texture for each look. Keeps no reference to the
    // sources.
    static std::optional<MovingGlobe> create(const Elevation& grid, const LandClasses* classes,
                                             std::uint32_t width, std::uint32_t height);
    // Paints the disc of `camera` and nothing outside it. One sample per step x step block of
    // pixels, taken at the block's center; the disc's edge stays at full resolution. `step` is
    // clamped to 1..kMaxMovingStep.
    void draw(Framebuffer& fb, const Camera& camera, TerrainStyle style, int step) const;
    std::uint32_t width() const { return width_; }
    std::uint32_t height() const { return height_; }
    // South to north, west to east.
    Rgb565 texel(TerrainStyle style, std::uint32_t x, std::uint32_t y) const {
        return texels_[plane(style) + static_cast<std::size_t>(y) * width_ + x];
    }
    std::size_t bytes() const {
        return static_cast<std::size_t>(width_) * height_ * 2 * sizeof(Rgb565) + sizeof(Tables);
    }

  private:
    static constexpr int kDepthBits = 13, kLatitudeBits = 13, kRatioBits = 10;
    struct Tables {
        std::array<std::uint16_t, (1U << kDepthBits) + 1> depth; // 1 - r^2 to z, 14-bit fraction
        std::array<std::uint16_t, 1U << kLatitudeBits> row;      // world y to a row's first texel
        std::array<std::uint16_t, (1U << kRatioBits) + 2> angle; // ratio to angle, 65536 a turn
    };
    MovingGlobe() = default;
    std::size_t plane(TerrainStyle style) const {
        return style == TerrainStyle::Map ? 0 : static_cast<std::size_t>(width_) * height_;
    }
    std::uint32_t width_ = 0, height_ = 0;
    std::unique_ptr<Rgb565[]> texels_;
    std::unique_ptr<Tables> tables_;
};
} // namespace globe
