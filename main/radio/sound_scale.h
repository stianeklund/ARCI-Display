// The frequencies that the picture of the received sound spans, from what the receive filter passes.
#pragma once

#include <cstdint>

#include "filter_scale.h"

namespace radio {

struct SoundScale {
    int low_hz = 0, high_hz = 3600;
    int filter_low_hz = -1, filter_high_hz = -1;  // The edges of the filter, -1 where not known
    int pitch_hz = -1;                            // Of CW, -1 for none
    int filter = -1;                              // Which of the radio's filters this is, see filter_in_use()
    bool mirrored = false;                        // Drawn with 0 Hz at the right, see lower_sideband()
    bool operator==(const SoundScale &) const = default;
};

// Just what the filter passes. All of the voice range when the edges are not known or cannot be true
SoundScale sound_scale(const FilterView &view);
// Another mode, and filter A or B, have edges of their own: another number for each
int filter_in_use(const FilterReadings &readings);

// Where the edges of the filter are going while the scale on screen is still the old one, -1 for no line
struct FilterLines {
    int low_hz = -1, high_hz = -1;
};
FilterLines filter_lines(const SoundScale &shown, const SoundScale &wanted);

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
