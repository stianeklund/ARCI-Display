// Whether the radio transmits, from the messages TX, RX, IF and AC.
#pragma once

#include <cstdint>

namespace radio {

enum class Keying : uint8_t { Normal, TuneCarrier };  // TX0 and TX1, TX2

class TxTracker {
public:
    // Without a confirmation by TX or IF for this time the end of the transmission was lost. Longer than the
    // 30 s after which ARCI ends its own transmissions, so that its RX; comes first
    static constexpr uint32_t kTimeLimitMs = 35000;

    // Each returns true when something below changed
    bool on_tx(Keying keying, uint32_t now_ms);
    bool on_rx();
    bool on_if(bool transmitting, uint32_t now_ms);
    bool on_tuner(bool tuning, uint32_t now_ms);  // P3 of AC
    bool tick(uint32_t now_ms);

    bool transmitting() const { return transmitting_; }
    bool tune_carrier() const { return tune_carrier_; }
    bool tuner_active() const { return tuner_active_; }

private:
    bool transmitting_ = false, tune_carrier_ = false, tuner_active_ = false;
    uint32_t confirmed_at_ = 0;  // Only read while one of them is true
};

}  // namespace radio
