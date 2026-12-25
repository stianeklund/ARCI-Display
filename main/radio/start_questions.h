// When the radio is asked for everything the screen shows: at the start, when it is switched on, and when the link
// is back, because ARCI only tells what changes.
#pragma once

#include <cstdint>

#include "link_monitor.h"

namespace radio {

class StartQuestions {
public:
    enum class Ask : uint8_t { Nothing, Power, All };

    static constexpr uint32_t kPowerAgainMs = 3000;
    // ARCI tells that the radio is on when its key is pressed. The radio needs some seconds before it answers, so
    // everything is asked a second time
    static constexpr uint32_t kAllAgainMs = 10'000;

    // About once a second. power_on: the radio said it since the last call
    Ask next(LinkMonitor::State link, bool power_on, uint32_t now_ms);

private:
    enum class Step : uint8_t { AskPower, WaitForPower, AskAllAgain, Done };

    Step step_ = Step::AskPower;
    uint32_t asked_at_ms_ = 0;
    LinkMonitor::State link_before_ = LinkMonitor::State::Unknown;
};

}  // namespace radio
