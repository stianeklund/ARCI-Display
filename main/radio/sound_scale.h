// The frequencies that the picture of the received sound spans, from what the receive filter passes.
#pragma once

#include <cstdint>

#include "filter_scale.h"

namespace radio {

struct SoundScale {
    int low_hz = 0, high_hz = 3600;
    int filter_low_hz = -1, filter_high_hz = -1;  // Lines at the edges of the filter, -1 for none
    int pitch_hz = -1;                            // Of CW, -1 for none
    bool operator==(const SoundScale &) const = default;
};

// A little more than the filter passes. All of the voice range when the edges are not known or cannot be true
SoundScale sound_scale(const FilterView &view);

// Every new scale empties the picture, so while the filter is turned the old one stays
class RestedScale {
public:
    static constexpr uint32_t kRestMs = 300;

    // wanted: what the filter gives now. Returns the scale to show
    const SoundScale &at(const SoundScale &wanted, uint32_t now_ms);
    void forget() { started_ = false; }  // The next one counts at once

private:
    SoundScale shown_, wanted_;
    uint32_t wanted_since_ = 0;
    bool started_ = false;
};

}  // namespace radio
