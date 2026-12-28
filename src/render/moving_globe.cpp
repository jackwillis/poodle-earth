// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
#include "globe/moving_globe.hpp"
#include "globe/terrain.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <new>
namespace globe {
namespace {
constexpr std::int32_t kOne28 = std::int32_t{1} << 28;
std::int32_t fixed28(double v) {
    return static_cast<std::int32_t>(std::floor(v * kOne28 + 0.5));
}
// The average color of the cells on one side of the shore, as RGB565 channels.
struct Mean {
    std::uint32_t r = 0, g = 0, b = 0, n = 0;
    void add(Rgb565 c) {
        r += c >> 11;
        g += (c >> 5) & 63U;
        b += c & 31U;
        ++n;
    }
    Rgb565 color() const {
        return static_cast<Rgb565>((((r + n / 2) / n) << 11) | (((g + n / 2) / n) << 5) |
                                   ((b + n / 2) / n));
    }
};
} // namespace
std::optional<MovingGlobe> MovingGlobe::create(const Elevation& grid, const LandClasses* classes,
                                               std::uint32_t width, std::uint32_t height) {
    if (width == 0 || height == 0 || grid.width() % width != 0 || grid.height() % height != 0 ||
        static_cast<std::uint64_t>(width) * height > 65536 || grid.west_deg() != -180 ||
        grid.east_deg() != 180 || grid.south_deg() != -90 || grid.north_deg() != 90)
        return std::nullopt;
    MovingGlobe out;
    const auto count = static_cast<std::size_t>(width) * height;
    out.texels_.reset(new (std::nothrow) Rgb565[count * 2]);
    out.tables_.reset(new (std::nothrow) Tables);
    if (!out.texels_ || !out.tables_)
        return std::nullopt;
    out.width_ = width;
    out.height_ = height;
    const auto sx = grid.width() / width, sy = grid.height() / height;
    for (const auto style : {TerrainStyle::Map, TerrainStyle::Relief})
        for (std::uint32_t y = 0; y < height; ++y)
            for (std::uint32_t x = 0; x < width; ++x) {
                // A texel is land or water, whichever has more cells, and never a blend of both.
                Mean land, water;
                for (std::uint32_t row = y * sy; row < (y + 1) * sy; ++row)
                    for (std::uint32_t col = x * sx; col < (x + 1) * sx; ++col) {
                        const auto meters = grid.meters(col, row);
                        const double lat = -90 + 180.0 * (row + 0.5) / grid.height();
                        const double lon = -180 + 360.0 * (col + 0.5) / grid.width();
                        auto color = terrain_color(meters, lat, style);
                        if (style == TerrainStyle::Map && !(meters >= 0 && lat < -60))
                            color = landclass_color(meters, classes ? classes->at(lat, lon)
                                                                    : LandClass::Unknown);
                        (meters >= 0 ? land : water).add(color);
                    }
                out.texels_[out.plane(style) + static_cast<std::size_t>(y) * width + x] =
                    (land.n >= water.n ? land : water).color();
            }
    auto& t = *out.tables_;
    for (std::size_t i = 0; i < t.depth.size(); ++i)
        t.depth[i] = static_cast<std::uint16_t>(std::floor(
            16384 * std::sqrt(std::min(1.0, (static_cast<double>(i) + 0.5) / (1U << kDepthBits))) +
            0.5));
    for (std::size_t i = 0; i < t.row.size(); ++i) {
        const double y = (static_cast<double>(i) + 0.5) * 2 / (1U << kLatitudeBits) - 1;
        const auto row =
            std::min(height - 1, static_cast<std::uint32_t>((std::asin(y) / kPi + 0.5) * height));
        t.row[i] = static_cast<std::uint16_t>(row * width);
    }
    for (std::size_t i = 0; i < t.angle.size(); ++i)
        t.angle[i] = static_cast<std::uint16_t>(
            std::atan((static_cast<double>(i) + 0.5) / (1U << kRatioBits)) * 32768 / kPi);
    return out;
}
void MovingGlobe::draw(Framebuffer& fb, const Camera& camera, TerrainStyle style, int step) const {
    if (!(camera.radius_px >= kMaxMovingStep) || !std::isfinite(camera.radius_px))
        return;
    step = std::clamp(step, 1, kMaxMovingStep);
    const Rgb565* const texels = texels_.get() + plane(style);
    const Tables& t = *tables_;
    const double inverse = 1 / camera.radius_px;
    const auto fx = static_cast<std::int32_t>(std::floor(camera.forward.x * 16384 + 0.5));
    const auto fy = static_cast<std::int32_t>(std::floor(camera.forward.y * 16384 + 0.5));
    const auto fz = static_cast<std::int32_t>(std::floor(camera.forward.z * 16384 + 0.5));
    const double du = step * inverse;
    const auto dx = fixed28(du), dwx = fixed28(du * camera.right.x),
               dwy = fixed28(du * camera.right.y), dwz = fixed28(du * camera.right.z);
    // First and last column of the disc on a row, as fill_disc draws it; empty when lo > hi.
    struct Span {
        int lo, hi;
    };
    const auto disc_span = [&](int y) {
        const double v = y + 0.5 - camera.center_y;
        const double d = camera.radius_px * camera.radius_px - v * v;
        if (d < 0)
            return Span{0, -1};
        const double half = std::sqrt(d);
        return Span{
            static_cast<int>(std::max(0.0, std::ceil(camera.center_x - half - 0.5))),
            static_cast<int>(std::max(
                -1.0, std::min(fb.width() - 1.0, std::floor(camera.center_x + half - 0.5))))};
    };
    for (int block = fb.first_row() / step * step; block < fb.end_row(); block += step) {
        const int first = std::max(block, fb.first_row());
        const int end = std::min(block + step, fb.end_row());
        // The block's row nearest the globe's center has the widest span: sample into that row,
        // then copy it to the others.
        const int widest = std::clamp(static_cast<int>(camera.center_y), first, end - 1);
        const Span span = disc_span(widest);
        if (span.lo > span.hi)
            continue;
        const double py = (camera.center_y - (block + step * 0.5)) * inverse;
        const int column = span.lo / step * step;
        const double px = (column + step * 0.5 - camera.center_x) * inverse;
        // 28-bit fractions; every sum stays inside a sphere little larger than 1, so below 2^31.
        auto x = fixed28(px);
        auto wx = fixed28(px * camera.right.x + py * camera.up.x);
        auto wy = fixed28(px * camera.right.y + py * camera.up.y);
        auto wz = fixed28(px * camera.right.z + py * camera.up.z);
        const auto y14 = fixed28(py) >> 14;
        const std::int32_t inside = kOne28 - y14 * y14;
        Rgb565* const row =
            fb.data() + static_cast<std::size_t>(widest) * static_cast<std::size_t>(fb.stride());
        for (int at = column; at <= span.hi; at += step) {
            const auto x14 = x >> 14;
            const std::int32_t left = std::max<std::int32_t>(inside - x14 * x14, 0);
            const std::int32_t z = t.depth[static_cast<std::uint32_t>(left) >> (28 - kDepthBits)];
            const std::int32_t gx = wx + z * fx, gy = wy + z * fy, gz = wz + z * fz;
            // World y is the north axis; longitude turns from +z toward +x (geometry.hpp).
            const auto north = std::clamp<std::int32_t>((gy + kOne28) >> (29 - kLatitudeBits), 0,
                                                        (1 << kLatitudeBits) - 1);
            // Longitude from the smaller over the larger coordinate, then the octant.
            const auto az = static_cast<std::uint32_t>(gz < 0 ? -gz : gz);
            const auto ax = static_cast<std::uint32_t>(gx < 0 ? -gx : gx);
            const bool steep = ax > az;
            const auto large = (steep ? ax : az) >> kRatioBits;
            const auto ratio = large == 0 ? 0U
                                          : std::min<std::uint32_t>((steep ? az : ax) / large,
                                                                    (1U << kRatioBits) + 1U);
            std::uint32_t angle = t.angle[ratio];
            if (steep)
                angle = 16384 - angle;
            if (gz < 0)
                angle = 32768 - angle;
            if (gx < 0)
                angle = 0U - angle;
            const auto east = (((angle + 32768U) & 0xFFFFU) * width_) >> 16;
            const Rgb565 color = texels[t.row[static_cast<std::size_t>(north)] + east];
            const int stop = std::min(at + step - 1, span.hi);
            for (int i = std::max(at, span.lo); i <= stop; ++i)
                row[i] = color;
            x += dx;
            wx += dwx;
            wy += dwy;
            wz += dwz;
        }
        for (int y = first; y < end; ++y) {
            if (y == widest)
                continue;
            const Span part = disc_span(y);
            if (part.lo <= part.hi)
                std::memcpy(row + static_cast<std::ptrdiff_t>(y - widest) * fb.stride() + part.lo,
                            row + part.lo,
                            static_cast<std::size_t>(part.hi - part.lo + 1) * sizeof(Rgb565));
        }
    }
}
} // namespace globe
