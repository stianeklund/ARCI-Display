// What the sound scope is told. No ESP-IDF headers, so tests on the PC can use it.
#pragma once

#include <cstdint>

namespace sound_scope {

// In pixels of the screen as it is seen. Without a width: not there
struct Area {
    int left = 0, top = 0, width = 0, height = 0;
    bool operator==(const Area &) const = default;
};

struct Places {
    Area spectrum;         // The curve with the waterfall below it
    int curve_height = 0;  // At the top of that area
    Area wave;
    bool operator==(const Places &) const = default;
};

enum class Source : uint8_t {
    Radio,  // What is received, and the sidetone
    Sent,   // The microphone as it goes to the radio. Silence while it does not
};

struct Look {
    Source source = Source::Radio;
    // While transmitting: new lines of the waterfall and the curve are red, and the filter's lines grey. The lines
    // from before stay as they are
    bool transmit = false;
    bool wave = false;  // The waveform is in sight. It begins empty each time. Else nothing is drawn in its place
    // Of the spectrum. Another scale starts an empty waterfall
    int low_hz = 0, high_hz = 3600;
    int filter_low_hz = -1, filter_high_hz = -1;  // Lines at the edges of the filter, -1 for none
    int pitch_hz = -1;                            // A line in the curve, -1 for none
    bool operator==(const Look &) const = default;
};

}  // namespace sound_scope
