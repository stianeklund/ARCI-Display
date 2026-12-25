// The value being turned as text for the screen: its name, the value with its unit, and the kind of track below it.
#pragma once

#include <array>
#include <cstdint>

#include "adjust_state.h"

namespace radio {

struct TurnedText {
    enum class Track : uint8_t {
        None,
        Level,   // From the left end, by Adjustment::fraction()
        Offset,  // From the middle, by the same fraction
    };
    const char *label = "";
    const char *short_label = "";  // Where the label has no room
    std::array<char, 12> text = {};
    Track track = Track::None;
};

TurnedText turned_text(const Adjustment &adjustment);

// The scale of the radio's gains, 0 to 255, as 0 to 100
int gain_percent(int gain);

}  // namespace radio
