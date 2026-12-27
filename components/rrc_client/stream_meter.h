#pragma once

#include <cstdint>

namespace rrc {

// What the received sound frames of one call say about the stream. The sender numbers a frame every packet time,
// sent or not, and counts its timestamp only over those it sends: while the sound is muted or the radio unit
// transmits, the numbers jump and the timestamp does not. That is no gap.
class StreamMeter {
public:
    void restart();  // A new call: its first frame follows nothing
    void frame(uint16_t sequence, uint32_t timestamp, uint16_t samples, uint32_t now_ms);

    // The longest time between two frames of an unbroken stream since the last call of this
    uint32_t take_longest_gap_ms();
    // The latest frame came after frames that were never sent: only a sign of life
    bool keep_alive_only() const { return keep_alive_only_; }

private:
    bool started_ = false;
    bool keep_alive_only_ = false;
    uint16_t sequence_ = 0;
    uint32_t timestamp_ = 0;
    uint32_t arrived_ms_ = 0;
    uint32_t longest_gap_ms_ = 0;
};

}  // namespace rrc
