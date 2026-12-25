// The value being turned as text for the screen: its name, the value with its unit, and the kind of track below it.
#pragma once

#include <array>
#include <cstdint>
#include <span>

#include "adjust_state.h"
#include "filter_scale.h"

namespace radio {

struct TurnedText {
    enum class Track : uint8_t {
        None,
        Level,   // From the left end, by Adjustment::fraction()
        Offset,  // From the middle, by the same fraction
    };
    // The meter that tells on transmit whether the value is right
    enum class Judge : uint8_t { Swr, Alc, Compression };
    // A figure below the track
    struct Tick {
        int value;
        const char *text;
    };
    const char *label = "";
    const char *short_label = "";  // Where the label has no room
    std::array<char, 12> text = {};
    Track track = Track::None;
    Judge judge = Judge::Swr;
    std::span<const Tick> ticks = {};  // At most 5
};

TurnedText turned_text(const Adjustment &adjustment);
TurnedText turned_text(const FilterReadings &readings, FilterControl control);  // Only for one that the filter has now

// The scale of the radio's gains, 0 to 255, as 0 to 100
int gain_percent(int gain);

}  // namespace radio
