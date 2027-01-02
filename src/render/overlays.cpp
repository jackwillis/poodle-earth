// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
#include "globe/overlays.hpp"
#include "globe/daynight.hpp"
#include "globe/fixed_text.hpp"
#include "globe/highlight.hpp"
#include "globe/measure.hpp"
#include "globe/trackball.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
namespace globe {
void draw_progress_bar(Framebuffer& fb, double progress) {
    const int rows = std::min(kProgressBarRows, fb.height());
    const int filled = static_cast<int>(std::clamp(progress, 0.0, 1.0) * fb.width());
    if (filled <= 0)
        return;
    for (int r = 0; r < rows; ++r) {
        const int y = fb.height() - rows + r;
        fb.fill_span(y, 0, filled - 1, r == 0 ? kProgressEdge : kProgressFill);
    }
}
namespace {
void place_text(char* out, std::size_t n, const char* label, LatLon q) {
    FixedText t(out, n);
    t.add(label);
    t.add(" ");
    t.add_lat_lon(q);
}
} // namespace
InfoCard Overlays::measure_card(const View& view, Units units) {
    const LatLon a = view.measure_a.value_or(LatLon{}), p = view.measure_b.value_or(a);
    const double km = great_circle_km(a, p);
    place_text(text_[0], sizeof text_[0], tr(Str::From), a);
    place_text(text_[1], sizeof text_[1], tr(Str::To), p);
    FixedText distance(text_[2], sizeof text_[2]);
    distance.add(tr(Str::GreatCircle));
    distance.add(" ");
    if (units == Units::Imperial) {
        distance.add_fixed(km * 0.621371, 0);
        distance.add(" mi");
    } else {
        distance.add_fixed(km, 0);
        distance.add(" km");
    }
    FixedText bearing(text_[3], sizeof text_[3]);
    bearing.add(tr(Str::InitialBearing));
    bearing.add(" ");
    bearing.add_fixed(initial_bearing_deg(a, p), 0);
    bearing.add(" ");
    bearing.add(tr(Str::Degrees));
    InfoCard card{};
    card.title = tr(Str::Distance);
    for (unsigned i = 0; i < 4; ++i)
        card.lines[i] = text_[i];
    card.line_count = 4;
    return card;
}
std::optional<Selection> Overlays::click(const Camera& camera, ScreenPoint at,
                                         const Selection& current, const InfoCard& shown) {
    const double x = (at.x - camera.center_x) / camera.radius_px;
    const double y = (at.y - camera.center_y) / camera.radius_px;
    if (!(x * x + y * y <= 1))
        return {};
    const auto v = unproject_to_sphere(camera, at);
    const auto world = camera.right * v.x + camera.up * v.y + camera.forward * v.z;
    if (country_scene_ == nullptr || countries_ == nullptr)
        return {};
    const auto city = place_scene_ != nullptr
                          ? place_scene_->pick(camera, at, kPlaceReachPx, selected_place(current))
                          : std::nullopt;
    const auto id = country_scene_->pick(from_unit_vector(world));
    // A place card, or the sea, clears the country focus.
    Selection picked;
    if (city)
        picked = {Selection::Kind::Place, *city};
    else if (id)
        picked = {Selection::Kind::Country, *id};
    if (city && places_ != nullptr) {
        card_ = place_card(*places_, *city, card_lines_);
        card_ready_ = true;
    } else if (id) {
        card_ = country_card(*countries_, *id, card_lines_);
        card_ready_ = true;
    } else if (current.kind == Selection::Kind::Country ||
               (current.kind == Selection::Kind::Place && shown.title != tr(Str::Distance))) {
        card_ = nothing_selected_card(); // the click cleared a selection
        card_ready_ = true;
    }
    return picked;
}
std::optional<Selection> Overlays::pick(const Camera& camera, ScreenPoint at,
                                        const Selection& current) const {
    const double x = (at.x - camera.center_x) / camera.radius_px;
    const double y = (at.y - camera.center_y) / camera.radius_px;
    if (!(x * x + y * y <= 1) || country_scene_ == nullptr || countries_ == nullptr)
        return std::nullopt;
    if (place_scene_ != nullptr)
        if (const auto city =
                place_scene_->pick(camera, at, kPlaceReachPx, selected_place(current)))
            return Selection{Selection::Kind::Place, *city};
    const auto v = unproject_to_sphere(camera, at);
    const auto world = camera.right * v.x + camera.up * v.y + camera.forward * v.z;
    if (const auto id = country_scene_->pick(from_unit_vector(world)))
        return Selection{Selection::Kind::Country, *id};
    return Selection{};
}
InfoCard Overlays::information_card(const Model& model, Frontend frontend) {
    const Selection s = model.selection;
    if (model.information.controls)
        return help_card(frontend);
    switch (model.information.subject) {
    case InfoSubject::Distance: {
        View measured;
        measured.measure_a = model.information.from;
        measured.measure_b = model.information.to;
        return measure_card(measured, model.prefs.units);
    }
    case InfoSubject::Selected:
        break;
    }
    // A row the installed catalog does not have (a trace from another edition) names nothing.
    if (s.kind == Selection::Kind::Country && countries_ != nullptr &&
        s.index < countries_->count())
        return country_card(*countries_, s.index, card_lines_);
    if (s.kind == Selection::Kind::Place && places_ != nullptr && s.index < places_->count())
        return place_card(*places_, s.index, card_lines_);
    return nothing_selected_card();
}
bool Overlays::clickable_at(const Camera& camera, ScreenPoint at, const Selection& selection,
                            bool measuring) const {
    const double x = (at.x - camera.center_x) / camera.radius_px;
    const double y = (at.y - camera.center_y) / camera.radius_px;
    if (!(x * x + y * y <= 1))
        return false;
    if (measuring)
        return true;
    return place_scene_ != nullptr &&
           place_scene_->pick(camera, at, kPlaceReachPx, selected_place(selection)).has_value();
}
std::optional<std::uint32_t> Overlays::place_at(const Camera& camera, ScreenPoint at,
                                                const Selection& selection, bool measuring) const {
    const double x = (at.x - camera.center_x) / camera.radius_px;
    const double y = (at.y - camera.center_y) / camera.radius_px;
    if (!(x * x + y * y <= 1) || measuring || place_scene_ == nullptr)
        return std::nullopt;
    return place_scene_->pick(camera, at, kPlaceReachPx, selected_place(selection));
}
std::optional<InfoCard> Overlays::take_card() {
    if (!card_ready_)
        return std::nullopt;
    card_ready_ = false;
    return card_;
}
Framebuffer* Overlays::compose(const Framebuffer& frame, const Camera& camera,
                               std::int64_t unix_seconds, bool quick, const Selection& selection,
                               const View& view) {
    const auto focus = focused_country(selection);
    const auto place = pointed_place(selection);
    const auto a = view.measure_a;
    const auto b = view.measure_b;
    if (!active(selection, view))
        return nullptr;
    if (copy_.has_value() && (copy_->width() != frame.width() || copy_->height() != frame.height()))
        copy_.reset();
    if (!copy_.has_value())
        copy_ = Framebuffer::create(frame.width(), frame.height());
    if (!copy_.has_value())
        return nullptr;
    Framebuffer& out = *copy_;
    std::memcpy(out.data(), frame.data(), frame.byte_size());
    if (view.night) {
        // The sun moves a quarter of a degree a minute: recompute at most every 30 s.
        if (sun_time_ == 0 || unix_seconds - sun_time_ >= 30 || unix_seconds < sun_time_) {
            sun_time_ = unix_seconds;
            sun_ = to_unit_vector(subsolar_point(unix_seconds));
        }
        if (quick)
            draw_terminator(out, camera, sun_, kTerminatorColor);
        else
            shade_night(out, camera, sun_);
    }
    if (a.has_value() && b.has_value())
        draw_measure(out, camera, *a, *b, kMeasureColor);
    else if (a.has_value())
        draw_measure_point(out, camera, *a, kMeasureColor);
    if (focus.has_value() && countries_ != nullptr) {
        if (!quick)
            fill_country_dither(out, camera, *countries_, *focus, kCountryHighlight,
                                highlight_scratch_);
        draw_country_outline(out, camera, *countries_, *focus, kCountryHighlight);
    }
    if (place.has_value() && !quick)
        place_scene_->draw_selected_dot(out, camera, *place);
    if (place.has_value())
        place_scene_->draw_pointer(out, camera, *place, kCountryHighlight);
    return &out;
}
} // namespace globe
