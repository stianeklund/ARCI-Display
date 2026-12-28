// ARCI, too, limits how long a transmission may go on. It uses the TX time limit of the client of a radio unit, which
// the display tells it with UITLnnn; (seconds). The answer does not matter: ARCI repeats the message, one without
// the command says ?;. After a restart ARCI has forgotten the value.
#pragma once

#include <array>
#include <optional>

namespace radio {

inline constexpr int kArciTxLimitMinS = 30;
inline constexpr int kArciTxLimitMaxS = 600;

using ArciTxLimitMessage = std::array<char, sizeof "UITLnnn;">;

// Nothing for a value that ARCI does not take
std::optional<ArciTxLimitMessage> tx_limit_message(int seconds);

// Whether ARCI still has to be told
class ArciTxLimit {
public:
    // False when there is no place for the message now. It is then offered again
    using Send = bool (*)(const char *message);

    // Whether ARCI is heard now. What it was told before it was lost does not count
    void link(bool heard);
    // ARCI does not have the value: it has just started, or the value changed
    void forgotten() { told_ = false; }
    bool due() const { return heard_ && !told_; }
    // Sends when due
    void tell(int seconds, Send send);

private:
    bool heard_ = false;
    bool told_ = false;
};

}  // namespace radio
