// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
#include "globe/terrain.hpp"
#include "globe/raster.hpp"
#include "globe/render.hpp"
#include "globe/trackball.hpp"
#include "terrain_world.hpp"
#include <algorithm>
#include <cmath>
#include <new>
namespace globe {
namespace {
struct Stop {
    int height, r, g, b;
};
constexpr Stop stops[] = {{-11000, 4, 12, 48},  {-2000, 12, 54, 112},  {-200, 30, 105, 168},
                          {-1, 80, 160, 205},   {0, 78, 134, 67},      {1000, 143, 158, 83},
                          {3000, 151, 110, 69}, {4500, 200, 185, 160}, {6000, 255, 255, 255}};
void fill_polygon(Framebuffer& fb, const Vec3* p, int count, Rgb565 color) {
    if (count < 3)
        return;
    double low = p[0].y, high = low;
    for (int i = 1; i < count; ++i) {
        low = std::min(low, p[i].y);
        high = std::max(high, p[i].y);
    }
    const int first = std::max(
        fb.first_row(),
        static_cast<int>(std::clamp(std::ceil(low - 0.5), 0.0, static_cast<double>(fb.height()))));
    const int end = std::min(
        fb.end_row(),
        static_cast<int>(std::clamp(std::ceil(high - 0.5), 0.0, static_cast<double>(fb.height()))));
    for (int y = first; y < end; ++y) {
        const double cy = y + 0.5;
        double left = 0, right = 0;
        bool found = false;
        for (int i = 0, j = count - 1; i < count; j = i++) {
            const auto a = p[j], b = p[i];
            if ((a.y <= cy && b.y > cy) || (b.y <= cy && a.y > cy)) {
                const double x = a.x + (cy - a.y) * (b.x - a.x) / (b.y - a.y);
                if (!found) {
                    left = right = x;
                    found = true;
                } else {
                    left = std::min(left, x);
                    right = std::max(right, x);
                }
            }
        }
        if (found) {
            const int x0 = static_cast<int>(
                std::clamp(std::ceil(left - 0.5), 0.0, static_cast<double>(fb.width())));
            const int x1 = static_cast<int>(std::clamp(std::ceil(right - 0.5), 0.0,
                                                       static_cast<double>(fb.width()))) -
                           1;
            if (x0 <= x1)
                fb.fill_span(y, x0, x1, color);
        }
    }
}
} // namespace
Rgb565 terrain_color(std::int16_t meters, double latitude, TerrainStyle style) {
    if (meters >= 0 && latitude < -60)
        return rgb565(255, 255, 255);
    if (style == TerrainStyle::Map)
        return landclass_color(meters, LandClass::Unknown);
    return hypsometric_color(meters);
}
// The Map land palette, one row per class (Unknown, Desert, Forest, GrassShrub, Tundra). Change the
// saturation of the whole look here; relief shading lifts each color a little per 500 m of height.
Rgb565 landclass_color(std::int16_t meters, LandClass kind) {
    if (meters < 0)
        return kMapOcean;
    struct Color {
        int r, g, b;
    };
    static constexpr Color map[kLandClassCount] = {
        {206, 214, 170}, {236, 208, 140}, {102, 166, 92}, {176, 200, 110}, {196, 204, 178}};
    const auto i = static_cast<unsigned>(kind);
    const auto c = map[i < kLandClassCount ? i : 0];
    const int lift = std::clamp(static_cast<int>(meters), 0, 6000) / 500 * 2;
    return rgb565(static_cast<std::uint8_t>(std::min(255, c.r + lift)),
                  static_cast<std::uint8_t>(std::min(255, c.g + lift)),
                  static_cast<std::uint8_t>(std::min(255, c.b + lift)));
}
Rgb565 hypsometric_color(std::int16_t meters) {
    const int h = meters;
    if (h <= stops[0].height)
        return rgb565(stops[0].r, stops[0].g, stops[0].b);
    for (std::size_t i = 1; i < sizeof(stops) / sizeof(stops[0]); ++i)
        if (h <= stops[i].height) {
            const auto a = stops[i - 1], b = stops[i];
            const int span = b.height - a.height, t = h - a.height;
            return rgb565(static_cast<std::uint8_t>(a.r + (b.r - a.r) * t / span),
                          static_cast<std::uint8_t>(a.g + (b.g - a.g) * t / span),
                          static_cast<std::uint8_t>(a.b + (b.b - a.b) * t / span));
        }
    return rgb565(255, 255, 255);
}
void TerrainScene::set_colors() {
    for (unsigned i = 0; i < 256; ++i) {
        const auto height = grid_.value(static_cast<std::uint8_t>(i));
        if (height >= 0 && first_land_ == 256)
            first_land_ = i;
        for (unsigned kind = 0; kind < kLandClassCount; ++kind)
            class_colors_[kind][i] = landclass_color(height, static_cast<LandClass>(kind));
        colors_[i] = terrain_color(height, 0, TerrainStyle::Relief);
    }
    // The latitude only grows with the row, so the rows below -60 degrees are a prefix.
    while (polar_rows_ < grid_.height() &&
           grid_.south_deg() + (grid_.north_deg() - grid_.south_deg()) *
                                   (static_cast<double>(polar_rows_) + 0.5) / grid_.height() <
               -60)
        ++polar_rows_;
}
std::size_t TerrainScene::required_bytes(const Elevation& grid) {
    return static_cast<std::size_t>(grid.width() + 1) * (grid.height() + 1) *
               (2 * sizeof(Vec3) + 1) +
           static_cast<std::size_t>(grid.width()) * grid.height() * (sizeof(CellBands) + 2) +
           list_bytes(static_cast<std::size_t>(grid.width()) * grid.height()) + 3072;
}
std::optional<TerrainScene> TerrainScene::create(const Elevation& grid, const LandClasses* classes,
                                                 std::size_t budget) {
    const auto corners = static_cast<std::size_t>(grid.width() + 1) * (grid.height() + 1);
    const auto cells = static_cast<std::size_t>(grid.width()) * grid.height();
    if (required_bytes(grid) > budget)
        return std::nullopt;
    std::unique_ptr<Vec3[]> world(new (std::nothrow) Vec3[corners]),
        projected(new (std::nothrow) Vec3[corners]);
    std::unique_ptr<CellBands[]> bands(new (std::nothrow) CellBands[cells]);
    if (!world || !projected || !bands)
        return std::nullopt;
    detail::initialize_terrain_world(world.get(), grid.width(), grid.height(), grid.west_deg(),
                                     grid.east_deg(), grid.south_deg(), grid.north_deg());
    TerrainScene scene(grid, std::move(world), std::move(projected), std::move(bands));
    scene.values_.reset(new (std::nothrow) std::uint8_t[corners]);
    scene.passes_.reset(new (std::nothrow) std::uint8_t[cells]);
    scene.class_cells_.reset(new (std::nothrow) std::uint8_t[cells]);
    if (list_bytes(cells) != 0)
        scene.order_.reset(new (std::nothrow) std::uint32_t[cells]);
    if (!scene.values_ || !scene.passes_ || !scene.class_cells_ ||
        (list_bytes(cells) != 0 && !scene.order_))
        return std::nullopt;
    scene.set_colors();
    for (std::uint32_t y = 0; y < grid.height(); ++y)
        for (std::uint32_t x = 0; x < grid.width(); ++x) {
            const double lat = grid.south_deg() +
                               (grid.north_deg() - grid.south_deg()) * (y + 0.5) / grid.height();
            const double lon =
                grid.west_deg() + (grid.east_deg() - grid.west_deg()) * (x + 0.5) / grid.width();
            scene.class_cells_[static_cast<std::size_t>(y) * grid.width() + x] =
                static_cast<std::uint8_t>(classes ? classes->at(lat, lon) : LandClass::Unknown);
        }
    const bool wrap = grid.west_deg() == -180 && grid.east_deg() == 180;
    for (std::uint32_t y = 0; y <= grid.height(); ++y)
        for (std::uint32_t x = 0; x <= grid.width(); ++x) {
            unsigned sum = 0, n = 0;
            for (int dy = -1; dy <= 0; ++dy)
                for (int dx = -1; dx <= 0; ++dx) {
                    int row = static_cast<int>(y) + dy, col = static_cast<int>(x) + dx;
                    if (row < 0 || row >= static_cast<int>(grid.height()))
                        continue;
                    if (wrap)
                        col =
                            (col + static_cast<int>(grid.width())) % static_cast<int>(grid.width());
                    if (col < 0 || col >= static_cast<int>(grid.width()))
                        continue;
                    sum += grid.cells()[static_cast<std::size_t>(row) * grid.width() +
                                        static_cast<unsigned>(col)];
                    ++n;
                }
            scene.values_[static_cast<std::size_t>(y) * (grid.width() + 1) + x] =
                static_cast<std::uint8_t>(sum / n);
        }
    return scene;
}
std::size_t TerrainScene::window_bytes(const Elevation& grid, std::uint32_t blocks) {
    return blocks * (kWindowCorners * (sizeof(Vec3) + 1) +
                     kWindowCells * (sizeof(CellBands) + 3 + sizeof(std::uint32_t)) +
                     2 * sizeof(std::uint16_t)) +
           (grid.width() + 1) * sizeof(Vec3) + (grid.height() + 1) * 2 * sizeof(double) +
           (grid.height() / kWindowBlock + 1) * sizeof(TerrainWindow::Row) + sizeof(TerrainWindow) +
           3072;
}
std::optional<TerrainScene> TerrainScene::create_window(const Elevation& grid,
                                                        const LandClasses* classes,
                                                        std::uint32_t blocks) {
    if (grid.width() % kWindowBlock != 0 || grid.height() % kWindowBlock != 0 || blocks == 0 ||
        window_bytes(grid, blocks) > kTerrainCacheBudget)
        return std::nullopt;
    const std::size_t corners = blocks * kWindowCorners, cells = blocks * kWindowCells;
    TerrainScene scene(grid, nullptr, std::unique_ptr<Vec3[]>(new (std::nothrow) Vec3[corners]),
                       std::unique_ptr<CellBands[]>(new (std::nothrow) CellBands[cells]));
    scene.window_.reset(new (std::nothrow) TerrainWindow);
    scene.values_.reset(new (std::nothrow) std::uint8_t[corners]);
    scene.passes_.reset(new (std::nothrow) std::uint8_t[cells]);
    scene.class_cells_.reset(new (std::nothrow) std::uint8_t[cells]);
    scene.order_.reset(new (std::nothrow) std::uint32_t[cells]);
    if (!scene.window_)
        return std::nullopt;
    auto& w = *scene.window_;
    w.columns = grid.width() / kWindowBlock;
    w.rows = grid.height() / kWindowBlock;
    w.capacity = blocks;
    w.column.reset(new (std::nothrow) Vec3[grid.width() + 1]);
    w.row_z.reset(new (std::nothrow) double[grid.height() + 1]);
    w.row_y.reset(new (std::nothrow) double[grid.height() + 1]);
    w.block_rows.reset(new (std::nothrow) TerrainWindow::Row[w.rows]);
    w.block_column.reset(new (std::nothrow) std::uint16_t[blocks]);
    w.block_row.reset(new (std::nothrow) std::uint16_t[blocks]);
    w.cells.reset(new (std::nothrow) std::uint8_t[cells]);
    if (!scene.projected_ || !scene.bands_ || !scene.values_ || !scene.passes_ ||
        !scene.class_cells_ || !scene.order_ || !w.column || !w.row_z || !w.row_y ||
        !w.block_rows || !w.block_column || !w.block_row || !w.cells)
        return std::nullopt;
    // The factors and products of initialize_terrain_world, kept apart.
    for (std::uint32_t x = 0; x <= grid.width(); ++x)
        w.column[x] = to_unit_vector(
            {0, grid.west_deg() + (grid.east_deg() - grid.west_deg()) * x / grid.width()});
    for (std::uint32_t y = 0; y <= grid.height(); ++y) {
        const auto row = to_unit_vector(
            {grid.south_deg() + (grid.north_deg() - grid.south_deg()) * y / grid.height(), 0});
        w.row_z[y] = row.z;
        w.row_y[y] = row.y;
    }
    scene.classes_ = classes;
    scene.set_colors();
    return scene;
}
bool TerrainScene::fit(const Camera& camera) {
    if (!window_)
        return true;
    ++token_; // a job started before this may not use the workspace
    auto& w = *window_;
    w.used = 0;
    const auto corner = [&w](std::uint32_t x, std::uint32_t y) {
        return Vec3{w.row_z[y] * w.column[x].x, w.row_y[y], w.row_z[y] * w.column[x].z};
    };
    const std::uint32_t half = kWindowBlock / 2;
    for (std::uint32_t by = 0; by < w.rows; ++by) {
        w.block_rows[by] = {w.used, 0};
        const auto y = by * kWindowBlock;
        // Of a block's corners the four outer ones are farthest from its middle, by the same
        // distances in the whole block row.
        const auto middle = corner(half, y + half);
        const auto south = corner(0, y) - middle, north = corner(0, y + kWindowBlock) - middle;
        const double reach = std::sqrt(std::max(dot(south, south), dot(north, north))) + 1e-9;
        const double pixels = reach * camera.radius_px + 1;
        for (std::uint32_t bx = 0; bx < w.columns; ++bx) {
            const auto v = to_camera_space(camera, corner(bx * kWindowBlock + half, y + half));
            const auto p = to_screen(camera, v);
            if (v.z < -reach || p.x < -pixels || p.x > camera.width + pixels || p.y < -pixels ||
                p.y > camera.height + pixels)
                continue;
            if (w.used == w.capacity) {
                w.used = 0;
                return false;
            }
            w.block_column[w.used] = static_cast<std::uint16_t>(bx);
            w.block_row[w.used] = static_cast<std::uint16_t>(by);
            ++w.used;
            ++w.block_rows[by].count;
        }
    }
    if (w.used == 0)
        return false;
    // Copy each block's cells and work out its corner values, as create() does for a whole grid.
    const auto width = static_cast<int>(grid_.width()), height = static_cast<int>(grid_.height());
    const bool wrap = grid_.west_deg() == -180 && grid_.east_deg() == 180;
    for (std::uint32_t block = 0; block < w.used; ++block) {
        const int west = w.block_column[block] * static_cast<int>(kWindowBlock),
                  south = w.block_row[block] * static_cast<int>(kWindowBlock);
        for (int y = 0; y < static_cast<int>(kWindowBlock); ++y)
            for (int x = 0; x < static_cast<int>(kWindowBlock); ++x) {
                const std::size_t to = block * kWindowCells +
                                       static_cast<std::size_t>(y) * kWindowBlock +
                                       static_cast<std::size_t>(x);
                w.cells[to] = grid_.cells()[static_cast<std::size_t>(south + y) * grid_.width() +
                                            static_cast<std::size_t>(west + x)];
                const double lat = grid_.south_deg() + (grid_.north_deg() - grid_.south_deg()) *
                                                           (south + y + 0.5) / grid_.height();
                const double lon = grid_.west_deg() + (grid_.east_deg() - grid_.west_deg()) *
                                                          (west + x + 0.5) / grid_.width();
                class_cells_[to] = static_cast<std::uint8_t>(classes_ ? classes_->at(lat, lon)
                                                                      : LandClass::Unknown);
            }
        for (int y = 0; y <= static_cast<int>(kWindowBlock); ++y)
            for (int x = 0; x <= static_cast<int>(kWindowBlock); ++x) {
                unsigned sum = 0, n = 0;
                for (int row = south + y - 1; row <= south + y; ++row)
                    for (int col = west + x - 1; col <= west + x; ++col) {
                        const int c = wrap ? (col + width) % width : col;
                        if (row < 0 || row >= height || c < 0 || c >= width)
                            continue;
                        sum += grid_.cells()[static_cast<std::size_t>(row) * grid_.width() +
                                             static_cast<std::size_t>(c)];
                        ++n;
                    }
                values_[block * kWindowCorners + static_cast<std::size_t>(y) * (kWindowBlock + 1) +
                        static_cast<std::size_t>(x)] = static_cast<std::uint8_t>(sum / n);
            }
    }
    return true;
}
TerrainScene::Where TerrainScene::where(std::size_t index) const {
    if (!window_) {
        const auto x = index % grid_.width(), y = index / grid_.width();
        const auto first = y * (grid_.width() + 1) + x;
        return {static_cast<std::uint32_t>(y), first, first + 1, first + grid_.width() + 2,
                first + grid_.width() + 1,     index};
    }
    // Cells count along the grid's rows, through the blocks of a block row from west to east: the
    // order of the whole grid with the unseen blocks left out. Clipped cells overlap, so the order
    // they are drawn in shows.
    const auto& w = *window_;
    const std::uint32_t block_row = w.block_row[index / kWindowCells];
    const auto& blocks = w.block_rows[block_row];
    const std::size_t inside = index - blocks.first * kWindowCells;
    const std::size_t across = static_cast<std::size_t>(blocks.count) * kWindowBlock;
    const std::size_t y = inside / across, along = inside % across;
    const std::size_t block = blocks.first + along / kWindowBlock, x = along % kWindowBlock;
    const std::size_t first = block * kWindowCorners + y * (kWindowBlock + 1) + x;
    return {static_cast<std::uint32_t>(block_row * kWindowBlock + y),
            first,
            first + 1,
            first + kWindowBlock + 2,
            first + kWindowBlock + 1,
            block * kWindowCells + y * kWindowBlock + x};
}
void TerrainScene::project_corner(std::size_t index, const Camera& camera) {
    Vec3 world;
    if (window_) {
        const auto& w = *window_;
        const std::size_t block = index / kWindowCorners, inside = index % kWindowCorners;
        const auto row = w.block_row[block] * kWindowBlock + inside / (kWindowBlock + 1);
        const auto& column =
            w.column[w.block_column[block] * kWindowBlock + inside % (kWindowBlock + 1)];
        world = {w.row_z[row] * column.x, w.row_y[row], w.row_z[row] * column.z};
    } else {
        world = world_[index];
    }
    const auto v = to_camera_space(camera, world);
    const auto screen = to_screen(camera, v);
    projected_[index] = {screen.x, screen.y, v.z};
}
void TerrainScene::bound_cell(std::size_t index, int height, int band_rows) {
    const auto at = where(index);
    const auto a = projected_[at.a], b = projected_[at.b], c = projected_[at.c],
               d = projected_[at.d];
    if (a.z < 0 && b.z < 0 && c.z < 0 && d.z < 0) {
        bands_[index] = {};
        return;
    }
    const double low = std::min({a.y, b.y, c.y, d.y}), high = std::max({a.y, b.y, c.y, d.y});
    const int begin =
        static_cast<int>(std::clamp(low, 0.0, static_cast<double>(height))) / band_rows;
    const int end = std::min(
        (height + band_rows - 1) / band_rows,
        static_cast<int>(std::clamp(high, 0.0, static_cast<double>(height))) / band_rows + 1);
    bands_[index] = {static_cast<std::int16_t>(begin), static_cast<std::int16_t>(end)};
}
unsigned PassPlan::pass_at(double x, double y) const {
    const double dx = x - focus.x, dy = y - focus.y;
    const double v = dx * dx + dy * dy;
    unsigned pass = 0;
    while (pass < kRefinePasses - 1 && v >= limit[pass])
        ++pass;
    return pass;
}
PassPlan make_pass_plan(const Camera& camera, ScreenPoint focus) {
    PassPlan plan;
    plan.focus = std::isfinite(focus.x) && std::isfinite(focus.y)
                     ? focus
                     : ScreenPoint{camera.center_x, camera.center_y};
    // Reach the far side of the disc.
    const double rx = plan.focus.x - camera.center_x, ry = plan.focus.y - camera.center_y;
    const double farthest = std::max(std::sqrt(rx * rx + ry * ry) + camera.radius_px, 1e-9);
    for (unsigned k = 0; k < kRefinePasses - 1; ++k) {
        const double edge = farthest * (k + 1) / kRefinePasses;
        plan.limit[k] = edge * edge;
    }
    return plan;
}
bool TerrainScene::disc_ocean_cell(std::size_t index) const {
    // first_land_ == 0 would make the smooth palette range empty; never skip then.
    const auto at = where(index);
    if (first_land_ == 0 || grid_.value(source()[at.cell]) >= 0)
        return false;
    return projected_[at.a].z > kDiscMargin && projected_[at.b].z > kDiscMargin &&
           projected_[at.c].z > kDiscMargin && projected_[at.d].z > kDiscMargin;
}
void TerrainScene::assign_pass(std::size_t index, const PassPlan& plan, bool skip_disc_ocean) {
    if (bands_[index].first == bands_[index].end || (skip_disc_ocean && disc_ocean_cell(index))) {
        passes_[index] = kNoPass;
        return;
    }
    const auto at = where(index);
    const auto a = at.a, b = at.b, c = at.c, d = at.d;
    const unsigned pass = plan.pass_at(
        (projected_[a].x + projected_[b].x + projected_[c].x + projected_[d].x) * 0.25,
        (projected_[a].y + projected_[b].y + projected_[c].y + projected_[d].y) * 0.25);
    passes_[index] = static_cast<std::uint8_t>(pass | (limb_cell(index) ? kLimbBit : 0));
    ++start_[pass + 1];
}
void TerrainScene::begin_lists() {
    start_.fill(0);
}
void TerrainScene::finish_lists() {
    for (unsigned k = 0; k < kRefinePasses; ++k)
        start_[k + 1] += start_[k];
    for (unsigned k = 0; k < kRefinePasses; ++k)
        fill_[k] = start_[k];
}
void TerrainScene::place_cell(std::size_t index) {
    const auto pass = cell_pass(index);
    if (pass != kNoPass)
        order_[fill_[pass]++] = static_cast<std::uint32_t>(index);
}
std::size_t TerrainScene::skip_to_limb(std::size_t from, std::size_t budget) const {
    const auto count = cell_count();
    while (from < count && budget != 0 && !is_limb(from)) {
        ++from;
        --budget;
    }
    return from;
}
namespace {
// Where the edge a-b crosses the horizon plane (z = 0). Both cells sharing an edge must compute the
// same point whichever way they walk it, or their clipped polygons overlap or leave a gap at the
// limb and the final pixels would depend on the order the cells are drawn in.
Vec3 horizon_crossing(const Vec3& a, const Vec3& b) {
    const bool swap = b.x < a.x || (b.x == a.x && (b.y < a.y || (b.y == a.y && b.z < a.z)));
    const Vec3& from = swap ? b : a;
    const Vec3& to = swap ? a : b;
    const double t = from.z / (from.z - to.z);
    return from + (to - from) * t;
}
} // namespace
bool TerrainScene::limb_cell(std::size_t index) const {
    const auto at = where(index);
    return projected_[at.a].z < 0 || projected_[at.b].z < 0 || projected_[at.c].z < 0 ||
           projected_[at.d].z < 0;
}
void TerrainScene::draw_cell(Framebuffer& fb, std::size_t index, int band, int band_rows,
                             TerrainStyle style, bool smooth) const {
    (void)band_rows;
    if (band < bands_[index].first || band >= bands_[index].end)
        return;
    const auto at = where(index);
    const Vec3 input[] = {projected_[at.a], projected_[at.b], projected_[at.c], projected_[at.d]};
    const auto index_value = source()[at.cell];
    const auto meters = grid_.value(index_value);
    const bool ice = meters >= 0 && at.row < polar_rows_;
    if (smooth && !ice && input[0].z >= 0 && input[1].z >= 0 && input[2].z >= 0 &&
        input[3].z >= 0) {
        const unsigned low = meters >= 0 ? first_land_ : 0;
        const unsigned high = meters >= 0 ? 255 : first_land_ - 1;
        const auto value = [&](std::size_t i) {
            return static_cast<double>(std::clamp(static_cast<unsigned>(values_[i]), low, high));
        };
        const auto a = value(at.a), b = value(at.b), c = value(at.c), d = value(at.d);
        const auto* palette = style == TerrainStyle::Map
                                  ? class_colors_[class_cells_[at.cell]].data()
                                  : colors_.data();
        fill_triangle_shaded(fb, input[0].x, input[0].y, a, input[1].x, input[1].y, b, input[2].x,
                             input[2].y, c, palette);
        fill_triangle_shaded(fb, input[0].x, input[0].y, a, input[2].x, input[2].y, c, input[3].x,
                             input[3].y, d, palette);
        return;
    }
    Vec3 clipped[8];
    int count = 0;
    Vec3 previous = input[3];
    for (const auto current : input) {
        if ((previous.z >= 0) != (current.z >= 0)) {
            clipped[count++] = horizon_crossing(previous, current);
        }
        if (current.z >= 0)
            clipped[count++] = current;
        previous = current;
    }
    const auto color =
        ice ? rgb565(255, 255, 255)
            : this->color(index_value, style, static_cast<LandClass>(class_cells_[at.cell]));
    fill_polygon(fb, clipped, count, color);
}
void TerrainScene::draw_base(Framebuffer& fb, const Camera& camera) const {
    const auto sx = std::max<std::uint32_t>(1, grid_.width() / 36),
               sy = std::max<std::uint32_t>(1, grid_.height() / 18);
    for (std::uint32_t y = 0; y < grid_.height(); y += sy)
        for (std::uint32_t x = 0; x < grid_.width(); x += sx) {
            const auto endx = std::min(x + sx, grid_.width()),
                       endy = std::min(y + sy, grid_.height());
            const auto value =
                grid_.cells()[static_cast<std::size_t>((y + endy) / 2) * grid_.width() +
                              (x + endx) / 2];
            if (grid_.value(value) < 0)
                continue;
            const auto project = [&](std::uint32_t col, std::uint32_t row) {
                const auto v = to_camera_space(
                    camera, world_[static_cast<std::size_t>(row) * (grid_.width() + 1) + col]);
                const auto p = to_screen(camera, v);
                return Vec3{p.x, p.y, v.z};
            };
            const Vec3 input[] = {project(x, y), project(endx, y), project(endx, endy),
                                  project(x, endy)};
            Vec3 clipped[8];
            int count = 0;
            auto previous = input[3];
            for (auto current : input) {
                if ((previous.z >= 0) != (current.z >= 0))
                    clipped[count++] =
                        previous + (current - previous) * (previous.z / (previous.z - current.z));
                if (current.z >= 0)
                    clipped[count++] = current;
                previous = current;
            }
            const double latitude = grid_.south_deg() + (grid_.north_deg() - grid_.south_deg()) *
                                                            (y + endy) * 0.5 / grid_.height();
            fill_polygon(fb, clipped, count, latitude < -60 ? rgb565(255, 255, 255) : kMovingLand);
        }
}
} // namespace globe
