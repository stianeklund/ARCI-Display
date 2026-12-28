#pragma once

#include <algorithm>
#include <cstdint>
#include <optional>

namespace rrc {

// When changed settings are written to flash, which stops the tasks: kAfterChangeMs after the latest change, and not
// while PTT or a key is active, nor until both have been off for kAfterKeyingMs. Times are a free running ms clock.
class WriteDelay {
public:
    static constexpr uint32_t kAfterChangeMs = 1000;
    static constexpr uint32_t kAfterKeyingMs = 2000;

    void changed(uint32_t now_ms) {
        pending_ = true;
        changed_ms_ = now_ms;
    }

    // At each start and end of PTT or keying, and also when both happened since the last call. `active`: now
    void activity(bool active, uint32_t now_ms) {
        active_ = active;
        keying_ = true;
        keyed_ms_ = now_ms;
    }

    // How long to sleep until the write is due, 0 if it is. Nothing: until something happens
    std::optional<uint32_t> wait_ms(uint32_t now_ms) {
        if (!pending_ || active_) {
            return std::nullopt;
        }
        uint32_t wait = left(changed_ms_, kAfterChangeMs, now_ms);
        if (keying_) {
            const uint32_t quiet = left(keyed_ms_, kAfterKeyingMs, now_ms);
            keying_ = quiet != 0;  // Forgotten once over, so that the clock's wrap cannot bring it back
            wait = std::max(wait, quiet);
        }
        return wait;
    }

    // The write starts now: what changes from here on is another one
    void writing() { pending_ = false; }

private:
    static uint32_t left(uint32_t since_ms, uint32_t length_ms, uint32_t now_ms) {
        const uint32_t passed = now_ms - since_ms;
        return passed >= length_ms ? 0 : length_ms - passed;
    }

    bool pending_ = false;
    bool active_ = false;
    bool keying_ = false;  // PTT or a key was active less than kAfterKeyingMs ago
    uint32_t changed_ms_ = 0;
    uint32_t keyed_ms_ = 0;
};

}  // namespace rrc
