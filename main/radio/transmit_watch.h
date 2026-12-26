// Whether it is known that the radio transmits or receives. Without that, nothing may be done that is refused on air.
#pragma once

#include <cstdint>

namespace radio {

class TransmitWatch {
public:
    // Without automatic updates (AI0) nothing tells the start of a transmission, so the answers must be new.
    // More than two questions fit in, because one answer can be lost
    static constexpr uint32_t kAskAgainMs = 900;
    static constexpr uint32_t kForgetMs = 3500;
    static_assert(3 * kAskAgainMs < kForgetMs);

    void heard(uint32_t now_ms);  // TX, RX or IF
    void forget() { known_ = false; }  // The link, the updates or the radio were off, or an end was lost
    void tick(uint32_t now_ms, bool automatic);

    bool known() const { return known_; }
    bool must_ask(uint32_t now_ms, bool automatic) const;  // IF;

private:
    bool known_ = false;
    uint32_t heard_at_ = 0;  // Only read while known
};

}  // namespace radio
