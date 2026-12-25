// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// What the reader typed into Find, as a bounded value that fits in the Model and in a Msg.
#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>
namespace globe {

enum class FindFilter : std::uint8_t { All, Countries, Cities };

// The longest query kept; longer text is cut. Names in the installed packs are at most 35 bytes.
constexpr std::size_t kFindQueryMax = 64;

class FindText {
  public:
    constexpr FindText() = default;
    // Keeps the printable ASCII of `text` (space to '~') up to kFindQueryMax characters.
    explicit constexpr FindText(std::string_view text) {
        for (const char c : text)
            append(c);
    }
    // Whether `c` was kept: printable ASCII, and there was room.
    constexpr bool append(char c) {
        if (c < ' ' || c > '~' || length_ == kFindQueryMax)
            return false;
        bytes_[length_++] = c;
        return true;
    }
    constexpr void erase_last() {
        if (length_ != 0)
            --length_;
    }
    constexpr std::string_view view() const { return {bytes_.data(), length_}; }
    friend constexpr bool operator==(const FindText& a, const FindText& b) {
        return a.view() == b.view(); // bytes past the end do not count
    }

  private:
    std::array<char, kFindQueryMax> bytes_{};
    std::uint8_t length_ = 0;
};

} // namespace globe
