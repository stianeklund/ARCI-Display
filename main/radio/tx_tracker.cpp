#include "tx_tracker.h"

namespace radio {

bool TxTracker::on_tx(Keying keying, uint32_t now_ms) {
    const bool tune_carrier = keying == Keying::TuneCarrier;
    const bool changed = !transmitting_ || tune_carrier != tune_carrier_;
    transmitting_ = true;
    tune_carrier_ = tune_carrier;
    confirmed_at_ = now_ms;
    return changed;
}

bool TxTracker::on_rx() {
    // IF can still say receive just after the start of the tuner, so only the end of a transmission ends the tuning
    if (!transmitting_) return false;
    transmitting_ = tune_carrier_ = tuner_active_ = false;
    return true;
}

bool TxTracker::on_if(bool transmitting, uint32_t now_ms) {
    if (!transmitting) return on_rx();
    // IF does not tell the tune carrier from other transmissions
    return on_tx(tune_carrier_ ? Keying::TuneCarrier : Keying::Normal, now_ms);
}

bool TxTracker::on_tuner(bool tuning, uint32_t now_ms) {
    if (tuning) confirmed_at_ = now_ms;
    const bool changed = tuning != tuner_active_;
    tuner_active_ = tuning;
    return changed;
}

bool TxTracker::tick(uint32_t now_ms) {
    if (!transmitting_ && !tuner_active_) return false;
    if (now_ms - confirmed_at_ <= kTimeLimitMs) return false;
    transmitting_ = tune_carrier_ = tuner_active_ = false;
    return true;
}

}  // namespace radio
