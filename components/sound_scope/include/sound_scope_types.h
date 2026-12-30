// What the sound scope is told. No ESP-IDF headers, so tests on the PC can use it.
#pragma once

#include <cstdint>

namespace sound_scope {

// In pixels of the screen as it is seen
struct Area {
    int left = 0, top = 0, width = 0, height = 0;
    int curve_height = 0;  // Of the spectrum, at the top of the area. The rest is the waterfall
    bool operator==(const Area &) const = default;
};

enum class Show : uint8_t {
    Spectrum,         // What is received: curve and waterfall
    MicrophoneWave,   // What the microphone gives, over the whole area
    RadioWave,        // The same for the sound of the radio, which holds the sidetone in CW
};

struct Look {
    Show show = Show::Spectrum;
    // Of the spectrum. Another scale starts an empty waterfall
    int low_hz = 0, high_hz = 3600;
    int filter_low_hz = -1, filter_high_hz = -1;  // Lines at the edges of the filter, -1 for none
    int pitch_hz = -1;                            // A line in the curve, -1 for none
    bool operator==(const Look &) const = default;
};

}  // namespace sound_scope
