#pragma once

#include <cstdint>

#include "client_ports.h"
#include "gain_ramp.h"

namespace rrc {

// One tone at two levels: on the speaker and in the PC's sound. A level of 0 leaves the sound of that side in place
class ToneOutputs {
public:
    ToneOutputs() { pc_.set(0); }  // Off until it is asked for

    // 0 (off) to 20, in steps of 2.5 dB
    void set_speaker(uint8_t step) { speaker_.aim(volume_gain(step)); }
    void set_pc(uint8_t step) { pc_.aim(volume_gain(step)); }

    // Both levels stay as they are: silence in changes nothing
    bool settled() const { return speaker_.settled() && pc_.settled(); }

    // `tone` in Q31. Active: there is one, also where it crosses zero
    ToneSample next(bool active, int32_t tone) {
        return {.speaker = side(speaker_, active, tone), .pc = side(pc_, active, tone)};
    }

private:
    static ToneSample::Side side(GainRamp &ramp, bool active, int32_t tone) {
        const int64_t level = static_cast<int64_t>(tone) * ramp.next();  // Q31 by Q15
        return {.active = active && !ramp.silent(), .level = static_cast<int16_t>(level >> 31)};
    }

    GainRamp speaker_;
    GainRamp pc_;
};

}  // namespace rrc
