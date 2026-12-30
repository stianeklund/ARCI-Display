// Which value of the receive filter is being changed, for the picture of it. The console announces only the notch and the
// CW shift: a knob for the cuts or the width is seen because the value changes while everything around it stays the same.
#pragma once

#include <cstdint>
#include <optional>

#include "filter_scale.h"

namespace radio {

class TurnedFilter {
public:
    static constexpr uint32_t kTurnedMs = 2000, kTouchedMs = 5000;  // Shown after the last change
    // The new values of another mode, band or filter come one after the other. None of them is a knob
    static constexpr uint32_t kSettleMs = 1000;

    // Whatever has filter values of its own, besides those in the readings
    struct Place {
        int band = -1, vfo = -1, memory_channel = -1;
        bool operator==(const Place &) const = default;
    };

    // Often. by_knob is false while another reason is known: a finger, or the answers to our own questions
    void set_radio(const FilterReadings &readings, const Place &place, bool by_knob, uint32_t now_ms);
    void touched(FilterControl control, uint32_t now_ms) { show(control, now_ms, kTouchedMs); }
    void turned(FilterControl control, uint32_t now_ms) { show(control, now_ms, kTurnedMs); }  // By a knob that is known
    void forget() { control_.reset(); }
    void tick(uint32_t now_ms);

    std::optional<FilterControl> control() const { return control_; }

private:
    void show(FilterControl control, uint32_t now_ms, uint32_t shown_ms);

    FilterReadings readings_;
    Place place_;
    uint32_t settling_since_ms_ = 0;
    bool settled_ = false;
    std::optional<FilterControl> control_;
    uint32_t since_ms_ = 0, shown_ms_ = 0;
};

}  // namespace radio
