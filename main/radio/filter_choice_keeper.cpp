#include "filter_choice_keeper.h"

namespace radio {

FilterChoiceKeeper::Message FilterChoiceKeeper::next(bool chosen, bool in_arci, uint32_t now_ms) {
    const bool waited = last_ == Message::None || now_ms - last_ms_ >= kIntervalMs;
    Message message = Message::None;
    if (chosen != in_arci) {
        if (waited || last_ != Message::Restore) message = Message::Restore;
    } else if (chosen && waited) {
        message = Message::Ask;  // Off is also what ARCI starts with
    }
    if (message != Message::None) {
        last_ = message;
        last_ms_ = now_ms;
    }
    return message;
}

}  // namespace radio
