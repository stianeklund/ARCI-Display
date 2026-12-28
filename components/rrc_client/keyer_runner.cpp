#include "keyer_runner.h"

namespace rrc {

TickSchedule::Due KeyerRunner::start(int64_t now_us) {
    latched_ = 0;
    fresh_ = 0;
    arm_in_ = {};
    disarmed_ = kAllLines;
    running_ = true;
    schedule_.start(now_us - TickSchedule::kPeriodUs);  // Due now
    return run(now_us);
}

TickSchedule::Due KeyerRunner::wake(int64_t now_us, uint8_t edges, uint8_t closed) {
    if (!running_) {
        if (edges == 0) {
            return {};  // The timer had fired before it was stopped
        }
        running_ = true;
        schedule_.start(now_us - TickSchedule::kPeriodUs);
    }
    // A press may be over before this task runs, so what the interrupt read counts, whatever the pin reads now
    latched_ |= closures(closed);
    fresh_ |= edges;
    return run(now_us);
}

uint8_t KeyerRunner::closures(uint8_t closed) const {
    uint8_t open = 0;
    for (size_t i = 0; i < kKeyLines; ++i) {
        const auto line = static_cast<KeyLine>(i);
        if ((closed & line_bit(line)) != 0 && keyer_.open(line)) {
            open |= line_bit(line);
        }
    }
    return open;
}

TickSchedule::Due KeyerRunner::run(int64_t now_us) {
    const TickSchedule::Due due = schedule_.take(now_us);
    for (uint32_t i = 0; i < due.run; ++i) {
        rearm();  // Before the read, so that no change falls between them
        // The keyer's clock is the time since boot, in whole ms rounded down. It is taken from the time the tick was
        // due, which never goes back, also when the phase of the ticks moves with a new press.
        const int64_t tick_us = due.newest_us - static_cast<int64_t>(due.run - 1 - i) * TickSchedule::kPeriodUs;
        keyer_.tick(contacts(), static_cast<uint32_t>(tick_us / 1000));
        hold_off_fresh();
    }
    // With all lines armed and read since, an edge from here on wakes the task again
    running_ = !(keyer_.at_rest() && disarmed_ == 0 && fresh_ == 0 && latched_ == 0);
    return due;
}

void KeyerRunner::rearm() {
    for (size_t i = 0; i < kKeyLines; ++i) {
        const auto line = static_cast<KeyLine>(i);
        if ((disarmed_ & line_bit(line)) == 0) {
            continue;
        }
        if (!keyer_.used(line)) {
            disarmed_ &= static_cast<uint8_t>(~line_bit(line));
            pins_.disarm(line);
        } else if (arm_in_[i] > 0) {
            --arm_in_[i];
        } else if (keyer_.settled(line)) {
            disarmed_ &= static_cast<uint8_t>(~line_bit(line));
            pins_.arm(line);
        }
    }
}

// A tick has now seen these edges. Their lines stay off for the debounce time, so that bounce interrupts only once.
// The ticks read the pins meanwhile.
void KeyerRunner::hold_off_fresh() {
    for (size_t i = 0; i < kKeyLines; ++i) {
        if ((fresh_ & line_bit(static_cast<KeyLine>(i))) != 0) {
            arm_in_[i] = ContactDebounce::kHoldMs;
        }
    }
    disarmed_ |= fresh_;
    fresh_ = 0;
}

Contacts KeyerRunner::contacts() {
    Contacts now = pins_.read();
    now.dot = now.dot || (latched_ & line_bit(KeyLine::kDot)) != 0;
    now.dash = now.dash || (latched_ & line_bit(KeyLine::kDash)) != 0;
    now.straight = now.straight || (latched_ & line_bit(KeyLine::kStraight)) != 0;
    latched_ = 0;
    return now;
}

}  // namespace rrc
