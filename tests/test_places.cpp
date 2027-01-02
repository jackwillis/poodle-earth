// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
#include "check.hpp"
#include "globe/bytes.hpp"
#include "globe/crc32.hpp"
#include "globe/overlays.hpp"
#include "globe/places.hpp"
#include <algorithm>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>
using namespace globe;
int main(int argc, char** argv) {
    const std::string root = argc > 1 ? argv[1] : ".";
    std::ifstream file(root + "/tests/data/places.gplc", std::ios::binary);
    std::vector<std::uint8_t> b((std::istreambuf_iterator<char>(file)), {});
    const auto data = Places::parse(b.data(), b.size());
    CHECK(data);
    if (!data)
        return 1;
    auto scene = PlaceScene::create(*data);
    CHECK(scene);
    if (!scene)
        return 1;
    const auto camera = make_camera({{0, 0}, 0, 50, 160, 120});
    CHECK(camera);
    if (!camera)
        return 1;
    CHECK(scene->pick(*camera, {80, 60}, 6) == 0);
    CHECK(!scene->pick(*camera, {90, 60}, 6));
    CHECK(!scene->pick(*camera, {105, 60}, 6));
    auto opposite = make_camera({{0, 180}, 0, 50, 160, 120});
    CHECK(opposite);
    if (opposite)
        CHECK(scene->pick(*opposite, {55, 60}, 6) == 1);
    CHECK(!scene->pick(*camera, {80, 60}, -1));
    // Dot boxes cover the painted 5x5 dot plus a pixel, front side only.
    std::vector<PlacedLabel> dots;
    scene->dot_boxes(*camera, dots);
    CHECK(dots.size() == 1 && dots[0].candidate == 0 && dots[0].box == (LabelBox{77, 57, 84, 64}));
    if (opposite) {
        scene->dot_boxes(*opposite, dots);
        CHECK(dots.size() == 1 && dots[0].candidate == 1);
    }
    auto fb = Framebuffer::create(160, 120);
    CHECK(fb);
    if (fb) {
        fb->clear(0);
        scene->draw(*fb, *camera);
        CHECK(fb->pixel(80, 60) != 0);
        CHECK(fb->pixel(0, 0) == 0);
        CHECK(fb->pixel(105, 60) == 0);
    }
    // The pointer (#394) stands beside the dot: it changes none of the dot's 5x5 pixels or its gap,
    // so size-class and capital symbols (#88) stay free to use them.
    const Rgb565 lit = rgb565(255, 90, 0);
    const auto pointed = [&](const Camera& view, std::uint32_t id, bool drew) {
        auto plain = Framebuffer::create(view.width, view.height);
        auto marked = Framebuffer::create(view.width, view.height);
        CHECK(plain && marked);
        LabelBox box{view.width, view.height, 0, 0};
        if (!plain || !marked)
            return box;
        plain->clear(0x1234);
        scene->draw(*plain, view);
        marked->clear(0x1234);
        scene->draw(*marked, view);
        CHECK(scene->draw_pointer(*marked, view, id, lit) == drew);
        std::size_t colored = 0, edged = 0;
        for (int y = 0; y < view.height; ++y)
            for (int x = 0; x < view.width; ++x) {
                const auto now = marked->pixel(x, y);
                if (now == plain->pixel(x, y))
                    continue;
                CHECK(now == lit || now == 0);
                (now == lit ? colored : edged) += 1;
                box = {std::min(box.left, x), std::min(box.top, y), std::max(box.right, x + 1),
                       std::max(box.bottom, y + 1)};
            }
        CHECK(!drew || (colored == 36 && edged > 0));
        CHECK(drew || (colored == 0 && edged == 0));
        return box;
    };
    CHECK(pointed(*camera, 0, true) == (LabelBox{74, 50, 87, 58})); // above the dot at (80, 60)
    // Country names keep clear of the painted pointer and a pixel around it, as they do of dots.
    scene->dot_boxes(*camera, dots, 0);
    CHECK(dots.size() == 2 && dots[1].candidate == 0 && dots[1].box == (LabelBox{73, 49, 88, 59}));
    scene->dot_boxes(*camera, dots, 1); // behind the globe: its dot and pointer are not drawn
    CHECK(dots.size() == 1);
    scene->dot_boxes(*camera, dots, 99);
    CHECK(dots.size() == 1);
    pointed(*camera, 1, false);  // behind the globe
    pointed(*camera, 99, false); // no such place
    // A dot at the window's top edge is pointed at from below, whole.
    const auto top = make_camera({{-80, 0}, 0, 50, 160, 104});
    CHECK(top);
    if (top)
        CHECK(pointed(*top, 0, true).top > 4);
    CardLines storage;
    const auto front = place_card(*data, 0, storage);
    CHECK(front.title == "Front" && front.line_count == 6);
    CHECK(front.lines[0] == "City" && front.lines[1] == "Coordinates: 0.00 N, 0.00 E");
    CHECK(place_card(*data, 100, storage).title.empty());
    {
        // Shipped cities: both hemispheres, two decimals, ASCII only, and no population line.
        std::ifstream shipped(root + "/data/cities.gplc", std::ios::binary);
        std::vector<std::uint8_t> c((std::istreambuf_iterator<char>(shipped)), {});
        const auto cities = Places::parse(c.data(), c.size());
        CHECK(cities);
        const struct {
            std::uint32_t qid;
            const char* name;
            const char* line;
        } expect[] = {{18808, "Pyongyang", "Coordinates: 39.02 N, 125.75 E"},
                      {90, "Paris", "Coordinates: 48.86 N, 2.35 E"},
                      {8646, "Hong Kong", "Coordinates: 22.28 N, 114.16 E"},
                      {174, "Sao Paulo", "Coordinates: 23.55 S, 46.63 W"},
                      {3130, "Sydney", "Coordinates: 33.87 S, 151.21 E"},
                      {1297, "Chicago", "Coordinates: 41.88 N, 87.63 W"}};
        for (const auto& e : expect) {
            std::optional<std::uint32_t> row;
            for (std::uint32_t i = 0; cities && i < cities->count(); ++i)
                if (cities->qid(i) == e.qid)
                    row = i;
            CHECK(row);
            if (!row)
                continue;
            const auto card = place_card(*cities, *row, storage);
            CHECK(card.title == e.name && card.lines[1] == e.line);
            CHECK(card.lines[2] == "Wikidata, retrieved Nov-Dec 2026");
            for (unsigned i = 0; i < card.line_count; ++i) {
                CHECK(card.lines[i].find("opulation") == std::string_view::npos);
                for (const char ch : card.lines[i])
                    CHECK(ch >= 32 && ch <= 126);
            }
        }
    }
    for (std::size_t n = 0; n < b.size(); ++n)
        CHECK(!Places::parse(b.data(), n));
    for (std::size_t i = 0; i < b.size(); ++i) {
        auto x = b;
        x[i] ^= 1;
        CHECK(!Places::parse(x.data(), x.size()));
    }
    auto reject = [&](std::size_t at, std::uint32_t value) {
        auto x = b;
        store_le32(x.data() + at, value);
        store_le32(x.data() + 20, crc32_extend(crc32(x.data(), 20), x.data() + 24, x.size() - 24));
        CHECK(!Places::parse(x.data(), x.size()));
    };
    reject(8, 4097);
    reject(24, 0);
    reject(28, 180000001);
    reject(36, 1);
    reject(40, 96);
    reject(44, 1);
    reject(48, 1);
    // The checksum covers these malformed texts, so only semantic validation can reject them.
    const auto reject_text = [](std::vector<std::uint8_t> pack) {
        store_le32(pack.data() + 20,
                   crc32_extend(crc32(pack.data(), 20), pack.data() + 24, pack.size() - 24));
        CHECK(!Places::parse(pack.data(), pack.size()));
    };
    auto control_text = b;
    control_text[24 + data->count() * 24] = '\n'; // first byte of the string table
    reject_text(control_text);
    auto unowned_text = b;
    unowned_text.push_back('X');
    store_le32(unowned_text.data() + 12, load_le32(b.data() + 12) + 1);
    reject_text(unowned_text); // a declared byte that belongs to no row
    // v1 places carry no tier; v2 places report the stored one, and it must be 0..3.
    CHECK(data->tier(0) == kLastPlaceTier && data->tier(1) == kLastPlaceTier);
    std::ifstream file2(root + "/tests/data/places-v2.gplc", std::ios::binary);
    std::vector<std::uint8_t> v2((std::istreambuf_iterator<char>(file2)), {});
    const auto tiered = Places::parse(v2.data(), v2.size());
    CHECK(tiered);
    if (!tiered)
        return 1;
    CHECK(tiered->tier(0) == 0 && tiered->tier(1) == 3 && tiered->tier(2) == kLastPlaceTier);
    for (std::size_t i = 0; i < v2.size(); ++i) {
        auto x = v2;
        x[i] ^= 1;
        CHECK(!Places::parse(x.data(), x.size()));
    }
    auto reject_v2 = [&](std::size_t at, std::uint32_t value) {
        auto x = v2;
        store_le32(x.data() + at, value);
        store_le32(x.data() + 20, crc32_extend(crc32(x.data(), 20), x.data() + 24, x.size() - 24));
        CHECK(!Places::parse(x.data(), x.size()));
    };
    reject_v2(44, 4); // tier above 3
    reject_v2(68, 99);
    // Candidates follow pack order, beside the dot, ranked by tier.
    const auto labels = tiered->label_candidates();
    CHECK(labels.size() == 2 && labels[0].text == "Front" && labels[0].priority == 0 &&
          labels[1].priority == -3 && labels[0].side == LabelSide::right &&
          labels[0].role == LabelRole::point);
    // Zoom picks the tiers: a whole globe names only the largest cities.
    const auto whole = make_camera({{0, 0}, 0, 50, 160, 120});
    const auto near = make_camera({{0, 0}, 0, 600, 160, 120});
    CHECK(whole && near);
    if (whole && near) {
        CHECK(max_place_tier(*whole) == 0 && max_place_tier(*near) == kLastPlaceTier);
        std::vector<LabelCandidate> picked;
        select_place_labels(*tiered, labels, *whole, picked);
        CHECK(picked.size() == 1 && picked[0].text == "Front");
        // Only cities on the near side can take a place in the batch: "Back" is behind this view.
        select_place_labels(*tiered, labels, *near, picked);
        CHECK(picked.size() == 1 && picked[0].text == "Front");
        select_place_labels(*tiered, labels, *near, picked, 0, kLastLargeCityTier);
        CHECK(picked.size() == 1 && picked[0].text == "Front");
        select_place_labels(*tiered, labels, *near, picked, kLastLargeCityTier + 1);
        CHECK(picked.empty());
        const auto behind = make_camera({{0, 150}, 0, 600, 160, 120});
        CHECK(behind);
        if (behind) {
            select_place_labels(*tiered, labels, *behind, picked, kLastLargeCityTier + 1);
            CHECK(picked.size() == 1 && picked[0].text == "Back");
            select_place_labels(*tiered, labels, *behind, picked, 0, kLastLargeCityTier);
            CHECK(picked.empty());
        }
    }
    // Dots, their label boxes and clicks follow one rule (#38), and the selected place is exempt.
    const auto tiers = PlaceScene::create(*tiered); // Front is tier 0, Back tier 3
    CHECK(tiers);
    const auto far_side = make_camera({{0, 180}, 0, 50, 160, 120});
    const auto far_near = make_camera({{0, 150}, 0, 600, 160, 120});
    CHECK(far_side && far_near);
    if (tiers && far_side && far_near) {
        const auto painted = [&](const Camera& view, bool selected_dot) {
            auto out = Framebuffer::create(160, 120);
            CHECK(out);
            std::size_t n = 0;
            if (!out)
                return n;
            out->clear(0x1234);
            tiers->draw(*out, view);
            if (selected_dot)
                tiers->draw_selected_dot(*out, view, 1);
            for (int y = 0; y < 120; ++y)
                for (int x = 0; x < 160; ++x)
                    n += out->pixel(x, y) != 0x1234;
            return n;
        };
        const auto spot =
            to_screen(*far_side, to_camera_space(*far_side, to_unit_vector(tiered->point(1))));
        CHECK(!tiers->marked(*far_side, 1) && tiers->marked(*far_side, 1, 1));
        CHECK(tiers->marked(*far_side, 0) && tiers->marked(*far_near, 1));
        CHECK(!tiers->marked(*far_near, 99) && !tiers->marked(*far_near, 99, 99));
        CHECK(painted(*far_side, false) == 0 && painted(*far_side, true) == 25);
        CHECK(painted(*far_near, false) == 25 && painted(*far_near, true) == 25);
        CHECK(!tiers->pick(*far_side, spot) && tiers->pick(*far_side, spot, 6, 1) == 1);
        tiers->dot_boxes(*far_side, dots);
        CHECK(dots.empty());
        tiers->dot_boxes(*far_side, dots, 1); // its dot and its pointer
        CHECK(dots.size() == 2 && dots[0].candidate == 1 && dots[1].candidate == 1);
        // It is named in the pass for its tier, before the others, though the zoom is too wide.
        std::vector<LabelCandidate> picked;
        select_place_labels(*tiered, labels, *far_side, picked);
        CHECK(picked.empty());
        select_place_labels(*tiered, labels, *far_side, picked, 0, kLastPlaceTier, 1);
        CHECK(picked.size() == 1 && picked[0].source == 1 &&
              picked[0].priority == kSelectedPlacePriority);
        select_place_labels(*tiered, labels, *far_side, picked, 0, kLastLargeCityTier, 1);
        CHECK(picked.empty());
        // The overlay adds the dot when the frame is settled, and only the pointer in quick frames.
        Overlays overlays;
        overlays.attach(nullptr, nullptr, &*tiered, &*tiers);
        auto frame = Framebuffer::create(160, 120);
        CHECK(frame);
        if (frame) {
            frame->clear(0x1234);
            const int x = static_cast<int>(spot.x + 0.5), y = static_cast<int>(spot.y + 0.5);
            const Selection back{Selection::Kind::Place, 1};
            const auto* settled = overlays.compose(*frame, *far_side, 0, false, back);
            CHECK(settled && settled->pixel(x, y) == 0xffff);
            const auto* quick = overlays.compose(*frame, *far_side, 0, true, back);
            CHECK(quick && quick->pixel(x, y) == 0x1234);
        }
    }
    // A pack without tiers has no classes to go by, so every place keeps its dot (the first checks
    // in this file draw one on a whole globe).
    CHECK(!data->has_tiers() && scene->marked(*camera, 0));
    const auto step = [](double radius) {
        return max_place_tier(*make_camera({{0, 0}, 0, radius, 100, 100}));
    };
    CHECK(step(79) == 0 && step(80) == 1 && step(139) == 1 && step(140) == 2 && step(259) == 2 &&
          step(260) == kLastPlaceTier);
    return TEST_MAIN_RESULT();
}
