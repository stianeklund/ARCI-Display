// A frequency as it is typed: digits and points, and what they mean.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "transverter_offset.h"

namespace radio {

class FrequencyEntry {
public:
    // A digit or the point. No more than nine digits and two points: the most the screen shows as a frequency
    void type(char character);
    void erase();  // The last character
    void clear() { *this = {}; }

    bool empty() const { return length_ == 0; }
    const char *text() const { return text_.data(); }  // To show while typing: exactly what was typed

    // With two points, or above 60000: Hz. Below 100: MHz. Else kHz. With a transverter also the first of MHz and
    // kHz that the radio can reach, because 144.2 is then not 144.2 kHz. Empty when the radio cannot go there
    std::optional<uint32_t> hz(const TransverterOffset &offset) const;

private:
    size_t digits() const { return length_ - points_; }

    std::array<char, 12> text_ = {};
    size_t length_ = 0;
    size_t points_ = 0;
};

}  // namespace radio
