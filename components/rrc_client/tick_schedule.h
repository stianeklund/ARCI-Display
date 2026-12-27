#pragma once

#include <algorithm>
#include <cstdint>

namespace rrc {

// Which 1 ms ticks are due. Every millisecond that passed is one tick, also after a delay.
class TickSchedule {
public:
    static constexpr int64_t kPeriodUs = 1000;
    // After a longer stall the rest is dropped: elements keyed in a burst would be heard by nobody
    static constexpr uint32_t kMaxCatchUp = 100;

    struct Due {
        uint32_t run = 0;      // Ticks to run now
        uint32_t dropped = 0;  // Ticks over the limit, not run
        uint32_t late_us = 0;  // Of the oldest one
        int64_t newest_us = 0;  // When the newest one was due
    };

    // The first tick is due one period later
    void start(int64_t now_us) { next_us_ = now_us + kPeriodUs; }

    Due take(int64_t now_us) {
        if (now_us < next_us_) {
            return {};
        }
        const auto late_us = static_cast<uint32_t>(now_us - next_us_);
        const auto due = static_cast<uint32_t>((now_us - next_us_) / kPeriodUs) + 1;
        next_us_ += due * kPeriodUs;
        const uint32_t run = std::min(due, kMaxCatchUp);
        return {.run = run, .dropped = due - run, .late_us = late_us, .newest_us = next_us_ - kPeriodUs};
    }

private:
    int64_t next_us_ = 0;
};

}  // namespace rrc
