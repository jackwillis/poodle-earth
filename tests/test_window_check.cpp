// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
#include "check.hpp"
#include "window_check.hpp"
#include <string_view>
#include <vector>
using namespace globe;

static WindowRows picture(const std::vector<std::uint8_t>& rows) {
    WindowRows out;
    for (const auto row : rows) {
        const std::uint8_t bytes[] = {row, 7, row, 0};
        CHECK(out.add(bytes, sizeof bytes));
    }
    return out;
}

int main() {
    const auto globe = picture({1, 2, 3, 4, 5});
    CHECK(globe.rows() == 5 && globe.sum() == picture({1, 2, 3, 4, 5}).sum());
    CHECK(globe.changed_from(globe).rows == 0);
    // The same rows in another order, or fewer of them, are another picture.
    CHECK(globe.sum() != picture({1, 3, 2, 4, 5}).sum());
    CHECK(globe.sum() != picture({1, 2, 3, 4}).sum());
    const auto changed = picture({1, 9, 3, 8, 5}).changed_from(globe);
    CHECK(changed.rows == 2 && changed.first == 1 && changed.last == 3);
    const auto taller = picture({1, 2, 3, 4, 5, 6}).changed_from(globe);
    CHECK(taller.rows == 6 && taller.first == 0 && taller.last == 5);
    CHECK(WindowRows{}.changed_from(globe).rows == 5);

    WindowRows full;
    const std::uint8_t byte = 0;
    for (int row = 0; row < WindowRows::kMaxRows; ++row)
        CHECK(full.add(&byte, 1));
    CHECK(!full.add(&byte, 1) && full.rows() == WindowRows::kMaxRows);
    full.clear();
    CHECK(full.rows() == 0 && full.add(&byte, 1));

    // A moment that is not half of a pair has nothing to say about a difference.
    TimingLog log;
    log.start(0, 0);
    CHECK(log_window_record(log, 5, {WindowMoment::Settled, 12, false, false, 3}, true, globe,
                            WindowRows{}, 90));
    CHECK(log.pending().find("\"moment\":\"settled\",\"line\":12,\"read\":true,\"held\":false,"
                             "\"owed\":false,\"width\":3,\"rows\":5") != std::string_view::npos);
    CHECK(log.pending().find("changed") == std::string_view::npos);
    log.clear_pending();
    CHECK(log_window_record(log, 6, {WindowMoment::Uncovered, 13, true, true, 3}, true,
                            picture({1, 9, 3, 8, 5}), globe, 90));
    CHECK(log.pending().ends_with("\"read_us\":90,\"changed\":2,\"first\":1,\"last\":3}\n"));
    return TEST_MAIN_RESULT();
}
