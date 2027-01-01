#include "signal_history.h"

#include <algorithm>

#include "meter_ballistics.h"

namespace radio {

bool SignalHistory::sample(int dots, uint32_t now_ms) {
    if (transmit_) return false;
    const bool changed = tick(now_ms);
    const auto value = static_cast<int8_t>(std::clamp(dots, 0, MeterBallistics::kFullScale));
    if (value_ == kEmpty) since_ = now_ms;  // The first column starts here
    value_ = value;
    highest_ = std::max(highest_, value);
    return changed;
}

bool SignalHistory::set_transmit(bool transmit, uint32_t now_ms) {
    if (transmit == transmit_) return false;
    bool changed = tick(now_ms);
    transmit_ = transmit;
    since_ = now_ms - since_;  // From a start to the time gone by, and back
    // One gap, also after many short transmissions in one second
    if (transmit && columns_.back() != kEmpty) {
        // What the running second had heard stays before the gap
        columns_.back() = std::max(columns_.back(), highest_);
        changed = push(kEmpty);
        since_ = 0;
        highest_ = kEmpty;
    } else if (!transmit && value_ != kEmpty) {
        value_ = 0;  // The meter starts from zero
        highest_ = std::max(highest_, value_);
    }
    return changed;
}

bool SignalHistory::tick(uint32_t now_ms) {
    if (transmit_ || value_ == kEmpty) return false;
    bool changed = false;
    for (; now_ms - since_ >= kColumnMs; since_ += kColumnMs) {
        changed |= push(highest_);
        highest_ = value_;
    }
    return changed;
}

void SignalHistory::clear() {
    columns_.fill(kEmpty);
    value_ = highest_ = kEmpty;
    since_ = 0;
}

// A steady signal in a full history changes nothing
bool SignalHistory::push(int8_t column) {
    const Columns before = columns_;
    std::copy(before.begin() + 1, before.end(), columns_.begin());
    columns_.back() = column;
    return columns_ != before;
}

}  // namespace radio
