#pragma once

#include <algorithm>
#include <cstdint>

namespace rrc {

// How many of OpenRRC's milliseconds are due at an entry into the core. The engine comes every 100 ms at least.
class ProtocolClock {
public:
    static constexpr uint32_t kStallMs = 500;    // A longer gap is a stall
    static constexpr uint32_t kMaxTicks = 200;  // Time over this is dropped, so that nothing happens in a burst

    struct Due {
        uint32_t ticks = 0;
        bool stalled = false;
    };

    // The engine stops coming on purpose: the time until the next advance() is neither due nor a stall
    void pause() { started_ = false; }

    Due advance(uint32_t now_ms) {
        if (!started_) {
            started_ = true;
            last_ms_ = now_ms;
            return {};
        }
        const uint32_t elapsed = now_ms - last_ms_;
        if (static_cast<int32_t>(elapsed) <= 0) {
            return {};  // A time a little older than the last one is not a wrap
        }
        last_ms_ = now_ms;
        return {.ticks = std::min(elapsed, kMaxTicks), .stalled = elapsed >= kStallMs};
    }

    // True if the next advance() will report a stall
    bool stalled_at(uint32_t now_ms) const {
        return started_ && static_cast<int32_t>(now_ms - last_ms_) >= static_cast<int32_t>(kStallMs);
    }

private:
    uint32_t last_ms_ = 0;
    bool started_ = false;
};

}  // namespace rrc
