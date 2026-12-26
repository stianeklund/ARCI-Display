// Auto filter A/B (UIFF) is kept by the display. ARCI does the work, but forgets the choice when it starts again, and
// does not say that it did. So the display asks for it while it is on, and gives it again when ARCI has another one.
#pragma once

#include <cstdint>

namespace radio {

class FilterChoiceKeeper {
public:
    enum class Message : uint8_t { None, Ask, Restore };

    // Between two questions, and before the choice is given again to an ARCI that did not take it
    static constexpr uint32_t kIntervalMs = 10'000;

    // About once a second, while ARCI answers. in_arci: what it told last.
    // The message counts as sent, so call it only when it can be
    Message next(bool chosen, bool in_arci, uint32_t now_ms);

private:
    Message last_ = Message::None;
    uint32_t last_ms_ = 0;  // Only read after a message
};

}  // namespace radio
