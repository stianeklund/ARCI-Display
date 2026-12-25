// Whether messages come in from ARCI, and whether the radio behind it is on.
#pragma once

#include <cstdint>

namespace radio {

class LinkMonitor {
public:
    enum class State : uint8_t {
        Unknown,  // Nothing received since the start. Not the same as off
        Connected,
        RadioOff,  // The link works, the radio says it is off
        Lost,      // No message for the time limit
    };

    // A quiet radio sends nothing for minutes, so silence is only a fault when ARCI does not answer either.
    // Two questions fit in the limit, because one answer can be lost
    static constexpr uint32_t kAskAfterMs = 10'000;
    static constexpr uint32_t kLostAfterMs = 25'000;
    static_assert(2 * kAskAfterMs < kLostAfterMs);

    explicit LinkMonitor(uint32_t now_ms) : last_message_ms_(now_ms), last_question_ms_(now_ms) {}

    void message(uint32_t now_ms);         // Any message from ARCI
    // PS1 is on, PS0 and PS9 are off. RadioOff only ends with PS1: ask PS; when the state goes from Lost to
    // RadioOff, because the message can have been lost with the link
    void power(bool on, uint32_t now_ms);
    void tick(uint32_t now_ms);            // About once a second
    // True when it is time to ask ARCI something, at most once in kAskAfterMs. Goes on while the link is lost.
    // also_with_messages: not only when nothing came in
    bool take_question(uint32_t now_ms, bool also_with_messages = false);

    State state() const { return state_; }

private:
    uint32_t last_message_ms_;
    uint32_t last_question_ms_;
    // Kept while the link is lost: the first message after that is seldom PS
    bool radio_off_ = false;
    uint32_t radio_off_since_ms_ = 0;
    State state_ = State::Unknown;
};

}  // namespace radio
