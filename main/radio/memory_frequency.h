// The frequency of the memory channel in use, as the IF messages give it
#pragma once

#include <cstdint>

namespace radio {

class MemoryFrequency {
public:
    // While transmitting ARCI answers IF; itself. It does not know the memory frequency and gives the one of VFO A
    void from_if(uint32_t hz, int channel, bool transmitting) {
        if (transmitting && hz_ != 0 && channel == channel_) return;
        hz_ = hz;
        channel_ = channel;
    }

    // 0: not known yet
    uint32_t hz() const { return hz_; }

private:
    uint32_t hz_ = 0;
    int channel_ = -1;
};

}  // namespace radio
