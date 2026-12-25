#include "start_questions.h"

#include <utility>

namespace radio {

void StartQuestions::missed() {
    step_ = Step::AskPower;
    link_before_ = LinkMonitor::State::Lost;
}

StartQuestions::Ask StartQuestions::next(LinkMonitor::State link, bool power_on, uint32_t now_ms) {
    using State = LinkMonitor::State;
    const State before = std::exchange(link_before_, link);
    if (link == State::Lost || link == State::RadioOff) {
        step_ = Step::AskPower;
        // The message that the radio is on again can have been lost with the link
        return before == State::Lost && link == State::RadioOff ? Ask::Power : Ask::Nothing;
    }

    const uint32_t waited_ms = now_ms - asked_at_ms_;
    if (waits_for_power() && power_on) {
        step_ = Step::AskAllAgain;
        asked_at_ms_ = now_ms;
        return Ask::All;
    }
    if (step_ == Step::AskPower || (step_ == Step::WaitForPower && waited_ms >= kPowerAgainMs)) {
        step_ = Step::WaitForPower;
        asked_at_ms_ = now_ms;
        return Ask::Power;
    }
    if (step_ == Step::AskAllAgain && waited_ms >= kAllAgainMs) {
        step_ = Step::Done;
        return Ask::All;
    }
    return Ask::Nothing;
}

}  // namespace radio
