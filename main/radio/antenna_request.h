// The antenna that was asked for with a touch, on its way to the task that sends it. That task can be busy with the
// network for seconds, and by then the radio may transmit. Every function may be called from any task, and none waits.
#pragma once

#include <atomic>
#include <cstdint>

namespace radio {

class AntennaRequest {
public:
    static constexpr uint32_t kMaxAgeMs = 1000;

    struct Taken {
        uint8_t antenna = 0;        // 0: nothing was asked for
        uint32_t time_left_ms = 0;  // 0: do not switch
    };

    // Whether the antenna may be switched now. Not before the first call
    void allow(bool allowed) { allowed_ = allowed; }
    void ask(uint8_t antenna, uint32_t now_ms);  // 1 to 8. The last one counts
    Taken take(uint32_t now_ms);

private:
    static constexpr uint32_t kAntennaBits = 4;

    std::atomic<bool> allowed_{false};
    std::atomic<uint32_t> asked_{0};  // The antenna in the low bits, and the time above it
};

}  // namespace radio
