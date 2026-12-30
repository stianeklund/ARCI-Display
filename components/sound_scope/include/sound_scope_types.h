// What the sound scope is told. No ESP-IDF headers, so tests on the PC can use it.
#pragma once

#include <cstdint>

namespace sound_scope {

// In pixels of the screen as it is seen. Without a width: not there
struct Area {
    int left = 0, top = 0, width = 0, height = 0;
    bool operator==(const Area &) const = default;
};

struct Place {
    Area area;             // The curve with the waterfall below it
    int curve_height = 0;  // At the top of that area, not more than 88
    bool operator==(const Place &) const = default;
};

enum class Source : uint8_t {
    Radio,  // What is received, and the sidetone
    Sent,   // The microphone as it goes to the radio. Silence while it does not
};

struct Look {
    Source source = Source::Radio;
    // While transmitting: the filter's lines are grey, because they do not apply to what is sent. All other colours of the
    // spectrum stay
    bool transmit = false;
    bool wave = false;  // The waveform stands in the place of the curve. It begins empty each time
    // Another scale starts an empty waterfall
    int low_hz = 0, high_hz = 3600;
    int filter_low_hz = -1, filter_high_hz = -1;  // Lines at the edges of the filter, -1 for none
    int pitch_hz = -1;                            // A line in the curve, -1 for none
    int covered_rows = 0;  // At the bottom, in pixels: something of LVGL lies over them
    bool operator==(const Look &) const = default;
};

}  // namespace sound_scope
