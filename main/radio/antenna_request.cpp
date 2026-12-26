#include "antenna_request.h"

namespace radio {

void AntennaRequest::ask(uint8_t antenna, uint32_t now_ms) { asked_ = now_ms << kAntennaBits | antenna; }

AntennaRequest::Taken AntennaRequest::take(uint32_t now_ms) {
    const uint32_t asked = asked_.exchange(0);
    Taken taken = {.antenna = static_cast<uint8_t>(asked & ((1u << kAntennaBits) - 1))};
    if (taken.antenna == 0) return taken;
    const uint32_t age = ((now_ms << kAntennaBits) - (asked - taken.antenna)) >> kAntennaBits;
    if (allowed_ && age < kMaxAgeMs) taken.time_left_ms = kMaxAgeMs - age;
    return taken;
}

}  // namespace radio
