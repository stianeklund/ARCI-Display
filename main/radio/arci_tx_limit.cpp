#include "arci_tx_limit.h"

#include <cstdio>

namespace radio {

std::optional<ArciTxLimitMessage> tx_limit_message(int seconds) {
    if (seconds < kArciTxLimitMinS || seconds > kArciTxLimitMaxS) return std::nullopt;
    ArciTxLimitMessage message;
    std::snprintf(message.data(), message.size(), "UITL%03d;", seconds);
    return message;
}

void ArciTxLimit::link(bool heard) {
    heard_ = heard;
    if (!heard) told_ = false;
}

void ArciTxLimit::tell(int seconds, Send send) {
    if (!due()) return;
    const auto message = tx_limit_message(seconds);
    told_ = message && send(message->data());
}

}  // namespace radio
