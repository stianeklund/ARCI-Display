#include "stream_meter.h"

#include <algorithm>

namespace rrc {

void StreamMeter::restart() {
    started_ = false;
    keep_alive_only_ = false;
}

void StreamMeter::frame(uint16_t sequence, uint32_t timestamp, uint16_t samples, uint32_t now_ms) {
    if (started_) {
        const uint16_t step = static_cast<uint16_t>(sequence - sequence_);
        if (step == 0 || step >= 0x8000) {
            return;  // Arrived twice, or overtaken
        }
        keep_alive_only_ = timestamp - timestamp_ != static_cast<uint32_t>(step) * samples;
        if (!keep_alive_only_) {
            longest_gap_ms_ = std::max(longest_gap_ms_, now_ms - arrived_ms_);
        }
    }
    started_ = true;
    sequence_ = sequence;
    timestamp_ = timestamp;
    arrived_ms_ = now_ms;
}

uint32_t StreamMeter::take_longest_gap_ms() {
    const uint32_t gap = longest_gap_ms_;
    longest_gap_ms_ = 0;
    return gap;
}

}  // namespace rrc
