#include "transmit_watch.h"

namespace radio {

void TransmitWatch::heard(uint32_t now_ms) {
    known_ = true;
    heard_at_ = now_ms;
}

void TransmitWatch::tick(uint32_t now_ms, bool automatic) {
    if (!automatic && now_ms - heard_at_ > kForgetMs) known_ = false;
}

bool TransmitWatch::must_ask(uint32_t now_ms, bool automatic) const {
    return !known_ || (!automatic && now_ms - heard_at_ >= kAskAgainMs);
}

}  // namespace radio
