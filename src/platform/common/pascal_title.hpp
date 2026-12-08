// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// A Toolbox Pascal string (a length byte, then at most 255 characters) built from text and
// decimal numbers, for the Classic timing title. Every append stops at 255 characters: a longer
// title is cut short, never written past the buffer. An unbounded version overran its 128-byte
// buffer on the G4 and crashed the timing build (#256).
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>
namespace globe {

class PascalTitle {
  public:
    static constexpr std::size_t kMaxLength = 255;

    void put(std::string_view text) {
        for (const char c : text) {
            if (length_ == kMaxLength)
                return;
            bytes_[++length_] = static_cast<unsigned char>(c);
        }
    }
    void number(std::uint64_t value) {
        std::array<char, 20> digits{}; // 2^64 - 1 has 20 decimal digits
        std::size_t count = 0;
        do {
            digits[count++] = static_cast<char>('0' + value % 10);
            value /= 10;
        } while (value != 0);
        while (count != 0 && length_ < kMaxLength)
            bytes_[++length_] = static_cast<unsigned char>(digits[--count]);
    }
    // The string with its length byte, ready for SetWTitle. Valid while this object lives.
    unsigned char* str255() {
        bytes_[0] = static_cast<unsigned char>(length_);
        return bytes_.data();
    }
    std::size_t length() const { return length_; }
    std::string_view text() const {
        return {reinterpret_cast<const char*>(bytes_.data() + 1), length_};
    }

  private:
    std::array<unsigned char, kMaxLength + 1> bytes_{};
    std::size_t length_ = 0;
};

} // namespace globe
