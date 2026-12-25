#include "link_monitor.h"

namespace radio {
namespace {
// The radio can still send a PS1 just after it was switched off. ARCI ignores it for the same time
constexpr uint32_t kLatePowerOnMs = 2000;
}  // namespace

void LinkMonitor::message(uint32_t now_ms) {
    last_message_ms_ = now_ms;
    state_ = radio_off_ ? State::RadioOff : State::Connected;
}

void LinkMonitor::power(bool on, uint32_t now_ms) {
    const bool late = on && radio_off_ && now_ms - radio_off_since_ms_ < kLatePowerOnMs;
    if (!on) radio_off_since_ms_ = now_ms;
    if (!late) radio_off_ = !on;
    message(now_ms);
}

void LinkMonitor::tick(uint32_t now_ms) {
    if (now_ms - last_message_ms_ > kLostAfterMs) state_ = State::Lost;
}

bool LinkMonitor::take_question(uint32_t now_ms, bool also_with_messages) {
    if (!also_with_messages && now_ms - last_message_ms_ < kAskAfterMs) return false;
    if (now_ms - last_question_ms_ < kAskAfterMs) return false;
    last_question_ms_ = now_ms;
    return true;
}

}  // namespace radio
