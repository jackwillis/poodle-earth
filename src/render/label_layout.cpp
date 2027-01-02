// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
#include "globe/label_layout.hpp"

#include "globe/countries.hpp"
#include "globe/trackball.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace globe {
namespace {

bool overlaps(LabelBox a, LabelBox b) {
    return a.left < b.right && b.left < a.right && a.top < b.bottom && b.top < a.bottom;
}

bool fits(const Camera& camera, LabelBox box) {
    if (box.left < 0 || box.top < 0 || box.right > camera.width || box.bottom > camera.height) {
        return false;
    }
    // The farthest corner combines the farthest x and y edges. Normalize before squaring.
    const double dx =
        std::max(std::abs(box.left - camera.center_x), std::abs(box.right - camera.center_x)) /
        camera.radius_px;
    const double dy =
        std::max(std::abs(box.top - camera.center_y), std::abs(box.bottom - camera.center_y)) /
        camera.radius_px;
    return dx * dx + dy * dy <= 1.0;
}

bool valid_metrics(LabelMetrics metrics) {
    constexpr int limit = kMaxViewportDimension;
    return metrics.left >= -limit && metrics.right <= limit && metrics.left < metrics.right &&
           metrics.ascent >= 0 && metrics.ascent <= limit && metrics.descent >= 0 &&
           metrics.descent <= limit && metrics.ascent + metrics.descent > 0;
}

// The text of a label cut into lines, each measured.
struct Wrapped {
    std::size_t count = 0;
    std::array<LabelLine, kMaxLabelLines> lines{};
    std::array<LabelMetrics, kMaxLabelLines> metrics{};
};

// Greedy wrap at spaces: a line takes words while it is at most max_width wide; a single word
// wider than that stays whole; the last line takes whatever is left. nullopt if the provider
// cannot measure a run or a measure is invalid.
std::optional<Wrapped> wrap(std::string_view text, int max_width, LabelRole role,
                            MeasureLabel measure, void* context) {
    Wrapped out;
    const auto measure_run = [&](std::size_t begin, std::size_t end) {
        const auto m = measure(context, text.substr(begin, end - begin), role);
        return m && valid_metrics(*m) ? m : std::nullopt;
    };
    std::size_t begin = 0;
    while (out.count < kMaxLabelLines) {
        std::size_t end = text.size();
        auto metrics = measure_run(begin, end);
        if (!metrics)
            return std::nullopt;
        // Not the last allowed line and too wide: pull the break back to the last space that fits.
        if (max_width > 0 && out.count + 1 < kMaxLabelLines &&
            metrics->right - metrics->left > max_width) {
            std::size_t space = begin;
            std::optional<LabelMetrics> fit;
            std::size_t fit_end = 0;
            while ((space = text.find(' ', space + 1)) != std::string_view::npos) {
                const auto m = measure_run(begin, space);
                if (!m)
                    return std::nullopt;
                if (m->right - m->left > max_width && fit)
                    break;
                fit = m; // the first word is kept even if it alone is too wide
                fit_end = space;
                if (m->right - m->left > max_width)
                    break;
            }
            if (fit) {
                end = fit_end;
                metrics = fit;
            }
        }
        out.lines[out.count] = {static_cast<std::uint8_t>(begin),
                                static_cast<std::uint8_t>(end - begin), 0};
        out.metrics[out.count++] = *metrics;
        if (end >= text.size())
            break;
        begin = end + 1; // the space
        while (begin < text.size() && text[begin] == ' ')
            ++begin;
        if (begin >= text.size())
            break;
    }
    return out;
}

} // namespace

std::optional<ScreenPoint> label_point(const Camera& camera, Vec3 anchor) {
    const Vec3 v = to_camera_space(camera, anchor);
    const ScreenPoint p = to_screen(camera, v);
    if (!is_front(v) || !(p.x >= 0 && p.x < camera.width && p.y >= 0 && p.y < camera.height))
        return std::nullopt;
    return p;
}

namespace {
bool meets_any(LabelBox box, int gap, std::span<const PlacedLabel> others) {
    const LabelBox padded{box.left - gap, box.top - gap, box.right + gap, box.bottom + gap};
    return std::any_of(others.begin(), others.end(),
                       [&](const PlacedLabel& other) { return overlaps(padded, other.box); });
}

// Puts one label, written as `text`, at its anchor or one step aside. `blocked(box, gap, avoiding)`
// says whether a box meets a label it may not step away from (false) or one it may (true).
template <class Blocked>
std::optional<PlacedLabel> fit_label(const Camera& camera, std::span<const LabelCandidate> batch,
                                     const LabelCandidate& label, std::string_view text,
                                     std::size_t index, MeasureLabel measure, void* context,
                                     const Blocked& blocked, const CountryScene* land = nullptr) {
    const auto at = label_point(camera, label.anchor);
    if (!at || text.empty())
        return std::nullopt;
    const ScreenPoint point = *at;

    const auto wrapped = wrap(text, label.max_width, label.role, measure, context);
    if (!wrapped) {
        return std::nullopt;
    }
    // One box for all lines: the widest line wide, every line one pitch high.
    int width = 0, ascent = 0, descent = 0;
    for (std::size_t i = 0; i < wrapped->count; ++i) {
        const auto& m = wrapped->metrics[i];
        width = std::max(width, m.right - m.left);
        ascent = std::max(ascent, m.ascent);
        descent = std::max(descent, m.descent);
    }
    const int pitch = ascent + descent;
    const int height = pitch * static_cast<int>(wrapped->count);
    const bool beside = label.side == LabelSide::right;
    const int left =
        beside ? static_cast<int>(point.x) + kMarkerGap : static_cast<int>(point.x) - width / 2;
    const int top = static_cast<int>(point.y) - height / 2;
    // Only a label beside its marker keeps clear of neighbours; centred labels may touch.
    // One that roams keeps off them too, so that two names never read as one.
    const int gap = beside ? kNeighbourGap : label.roams ? kDuckMargin : 0;
    const auto box_at = [&](int dx, int dy) {
        return LabelBox{left + dx, top + dy, left + dx + width, top + dy + height};
    };
    const auto taken = [&](LabelBox box) { return blocked(box, gap, false); };
    const auto avoided = [&](LabelBox box) { return blocked(box, beside ? gap : 0, true); };
    LabelBox box = box_at(0, 0);
    // A leading country may step away from another name; any other name gives way to it.
    const bool met_name = taken(box);
    const bool searches = label.leading || label.roams;
    if (!fits(camera, box) || (met_name && !searches))
        return std::nullopt;
    if (met_name || avoided(box)) {
        if (beside)
            return std::nullopt; // a label beside its marker is dropped, never moved
        // Try up, down, right, then left before dropping the label. Each step starts from the
        // unmoved box, and none is longer than kMaxLabelShift.
        const int up = std::min(height / 2 + kDuckMargin, kMaxLabelShift);
        const int across = std::min(width / 2 + kDuckMargin, kMaxLabelShift);
        const auto middle_of = [&](LabelBox spot) {
            const Vec3 middle = unproject_to_sphere(
                camera, {(spot.left + spot.right) / 2.0, (spot.top + spot.bottom) / 2.0});
            return camera.right * middle.x + camera.up * middle.y + camera.forward * middle.z;
        };
        // Whether a box's middle is nearer this label's anchor than any other in the batch.
        const auto at_home = [&](Vec3 middle) {
            const double own = dot(label.anchor, middle);
            return std::none_of(batch.begin(), batch.end(), [&](const LabelCandidate& other) {
                return dot(other.anchor, middle) > own;
            });
        };
        // Whether a spot is on open water reached straight from this label's own coast. A
        // landlocked country meets a neighbour first, and is not named at sea. The steps are finer
        // than the land between Lesotho and the sea, on the smallest globe.
        const auto off_own_coast = [&](Vec3 middle) {
            if (land->pick(from_unit_vector(middle)))
                return false;
            constexpr int kSteps = 16;
            for (int step = 1; step < kSteps; ++step) {
                const double along = static_cast<double>(step) / kSteps;
                const auto point = normalized(label.anchor * (1 - along) + middle * along);
                if (!land->covers(static_cast<std::uint32_t>(index), point))
                    return !land->pick(from_unit_vector(point));
            }
            return true;
        };
        // A label that roams asks the map: its own country will do at once. The first spot off its
        // coast that passes the rule above is kept in case there is none.
        std::optional<LabelBox> water;
        const auto on_own_land = [&](LabelBox spot, Vec3 middle) {
            if (land->covers(static_cast<std::uint32_t>(index), middle))
                return true;
            if (!water && at_home(middle) && off_own_coast(middle))
                water = spot;
            return false;
        };
        const bool asks_map = label.roams && land != nullptr;
        const auto try_steps = [&](int dx, int dy, bool corners, bool home) {
            using Step = std::array<int, 2>;
            const std::array<Step, 4> straight{{{0, -dy}, {0, dy}, {dx, 0}, {-dx, 0}}};
            const std::array<Step, 4> diagonal{{{dx, -dy}, {-dx, -dy}, {dx, dy}, {-dx, dy}}};
            for (const auto& step : corners ? diagonal : straight) {
                const auto moved = box_at(step[0], step[1]);
                if (fits(camera, moved) && !taken(moved) && !avoided(moved) &&
                    (!home || (asks_map ? on_own_land(moved, middle_of(moved))
                                        : at_home(middle_of(moved))))) {
                    box = moved;
                    return true;
                }
            }
            return false;
        };
        // A label that searches looks for a spot of its own, near before far.
        bool found =
            searches && (try_steps(across, up, false, true) || try_steps(across, up, true, true));
        for (int step = kLeadingLabelStep; searches && !found && step <= kLeadingLabelShift;
             step += kLeadingLabelStep)
            found = try_steps(step, step, false, true) || try_steps(step, step, true, true);
        if (!found && water) {
            box = *water;
            found = true;
        }
        found = found || (!label.roams && try_steps(across, up, false, false));
        if (!found)
            return std::nullopt;
    }
    PlacedLabel placed{index, box.left - wrapped->metrics[0].left, box.top + ascent, box};
    if (wrapped->count > 1) {
        placed.line_count = static_cast<std::uint8_t>(wrapped->count);
        placed.line_pitch = static_cast<std::int16_t>(pitch);
        for (std::size_t i = 0; i < wrapped->count; ++i) {
            const auto& m = wrapped->metrics[i];
            // Centred labels centre each line in the box; labels beside a dot align left.
            const int line_width = m.right - m.left;
            const int line_left = beside ? box.left : box.left + (width - line_width) / 2;
            placed.lines[i] = wrapped->lines[i];
            placed.lines[i].x = static_cast<std::int16_t>(line_left - m.left);
        }
        placed.baseline_x = placed.lines[0].x;
    } else {
        // A single line keeps the box's own left edge, as an unwrapped label always has.
        placed.baseline_x = box.left - wrapped->metrics[0].left;
    }
    return placed;
}

} // namespace

std::size_t label_runs(const PlacedLabel& placed, std::string_view text,
                       std::array<LabelRun, kMaxLabelLines>& out) {
    if (placed.line_count == 0) {
        out[0] = {text, placed.baseline_x, placed.baseline_y};
        return 1;
    }
    for (std::size_t i = 0; i < placed.line_count; ++i) {
        const auto& line = placed.lines[i];
        out[i] = {text.substr(line.begin, line.length), line.x,
                  placed.baseline_y + static_cast<int>(i) * placed.line_pitch};
    }
    return placed.line_count;
}

std::optional<PlacedLabel>
place_label(const Camera& camera, std::span<const LabelCandidate> candidates, std::size_t index,
            MeasureLabel measure, void* context, std::span<const PlacedLabel> names,
            std::span<const PlacedLabel> avoid, const CountryScene* land) {
    if (index >= candidates.size() || !measure)
        return std::nullopt;
    const auto& label = candidates[index];
    const auto blocked = [&](LabelBox box, int gap, bool avoiding) {
        return meets_any(box, gap, avoiding ? avoid : names);
    };
    for (std::size_t form = label.longest; form <= label.shorter.size(); ++form)
        if (auto placed = fit_label(camera, candidates, label, label_form(label, form), index,
                                    measure, context, blocked, land)) {
            placed->form = static_cast<std::uint8_t>(form);
            return placed;
        }
    return std::nullopt;
}

std::size_t place_labels(const Camera& camera, std::span<const LabelCandidate> candidates,
                         MeasureLabel measure, void* context, std::span<PlacedLabel> output,
                         std::span<const PlacedLabel> avoid, std::span<const std::size_t> first) {
    const auto cap = std::min(output.size(), kMaxPlacedLabels);
    if (cap == 0 || !measure || candidates.size() > kMaxLabelCandidates) {
        return 0;
    }

    std::array<std::uint16_t, kMaxLabelCandidates> order;
    std::array<bool, kMaxLabelCandidates> preferred{};
    for (std::size_t i = 0; i < candidates.size(); ++i) {
        order[i] = static_cast<std::uint16_t>(i);
    }
    for (const auto index : first) {
        if (index < candidates.size())
            preferred[index] = true;
    }
    const auto end = order.begin() + static_cast<std::ptrdiff_t>(candidates.size());
    std::sort(order.begin(), end, [candidates, &preferred](auto a, auto b) {
        if (preferred[a] != preferred[b])
            return preferred[a];
        const int pa = candidates[a].priority;
        const int pb = candidates[b].priority;
        return pa == pb ? a < b : pa > pb;
    });

    std::size_t count = 0;
    for (auto index = order.begin(); index != end && count < cap; ++index) {
        if (const auto placed = place_label(camera, candidates, *index, measure, context,
                                            output.first(count), avoid))
            output[count++] = *placed;
    }
    return count;
}

std::size_t reattach_labels(const Camera& from, const Camera& to,
                            std::span<const LabelCandidate> candidates,
                            std::span<PlacedLabel> placed, std::span<const PlacedLabel> ahead) {
    std::size_t kept = 0;
    for (const auto& label : placed) {
        if (label.candidate >= candidates.size())
            continue;
        const auto& candidate = candidates[label.candidate];
        const auto at = label_point(to, candidate.anchor);
        if (!at)
            continue;
        const ScreenPoint p = *at;
        // place_labels puts the box at whole-pixel offsets from the truncated anchor point, so the
        // shift between the two truncated points keeps the label where placement would put it.
        const ScreenPoint q = to_screen(from, to_camera_space(from, candidate.anchor));
        const int dx = static_cast<int>(p.x) - static_cast<int>(q.x);
        const int dy = static_cast<int>(p.y) - static_cast<int>(q.y);
        PlacedLabel moved = label;
        moved.box = {label.box.left + dx, label.box.top + dy, label.box.right + dx,
                     label.box.bottom + dy};
        moved.baseline_x += dx;
        moved.baseline_y += dy;
        for (std::size_t i = 0; i < moved.line_count; ++i)
            moved.lines[i].x = static_cast<std::int16_t>(moved.lines[i].x + dx);
        if (!fits(to, moved.box))
            continue;
        const int gap = candidate.side == LabelSide::right ? kNeighbourGap : 0;
        const LabelBox padded{moved.box.left - gap, moved.box.top - gap, moved.box.right + gap,
                              moved.box.bottom + gap};
        const auto hit = [padded](const PlacedLabel& other) { return overlaps(padded, other.box); };
        if (std::any_of(ahead.begin(), ahead.end(), hit) ||
            std::any_of(placed.begin(), placed.begin() + static_cast<std::ptrdiff_t>(kept), hit))
            continue;
        placed[kept++] = moved;
    }
    return kept;
}

} // namespace globe
