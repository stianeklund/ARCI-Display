#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "client_ports.h"

namespace rrc {

// How much of the radio's sound was lost in the last minute, from the running counters of ReceiveStats. A frame that
// comes late is counted as late and taken off the lost ones again, so it stays missing once.
class LossWindow {
public:
    static constexpr uint32_t kStepMs = 5000;
    static constexpr size_t kSteps = 12;  // The window: 55 to 60 s
    static constexpr uint32_t kEnoughSent = 200;

    // With the counters as they are now. Out of a call the window is empty, and the next one starts anew.
    // In tenths of a percent, 0 to 1000, and at least 1 if anything is missing. Nothing while fewer than kEnoughSent
    // frames were sent in the window
    std::optional<uint16_t> update(const ReceiveStats &counts, bool in_call, uint32_t now_ms);

private:
    struct Mark {
        uint32_t at_ms;
        uint32_t frames;
        uint32_t lost;
        uint32_t late;
    };
    const Mark &oldest() const { return marks_[first_]; }
    const Mark &newest() const { return marks_[(first_ + size_ - 1) % kSteps]; }
    void drop_oldest();

    std::array<Mark, kSteps> marks_{};
    size_t first_ = 0;
    size_t size_ = 0;
};

}  // namespace rrc
