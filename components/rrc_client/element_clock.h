#pragma once

#include <cstdint>
#include <optional>

namespace rrc {

// How evenly elements start: the time between two starts, less the number of keyer ticks between them
class ElementClock {
public:
    // After a longer pause a new sequence begins and nothing is compared
    static constexpr uint32_t kMaxGapTicks = 1000;

    // The next element is not compared with the last: the ticks stopped, and their phase moves when they start again
    void reset() { started_ = false; }

    std::optional<int32_t> start(uint32_t tick, int64_t now_us) {
        std::optional<int32_t> deviation_us;
        if (started_ && tick - tick_ <= kMaxGapTicks) {
            deviation_us = static_cast<int32_t>(now_us - us_ - static_cast<int64_t>(tick - tick_) * 1000);
        }
        started_ = true;
        tick_ = tick;
        us_ = now_us;
        return deviation_us;
    }

private:
    bool started_ = false;
    uint32_t tick_ = 0;
    int64_t us_ = 0;
};

}  // namespace rrc
