// Messages of the radio that count each time they arrive, also when the value is the same as before. They
// go through radio_event_subject: an int subject would only pass on changes.
#pragma once

#include <cstdint>

namespace radio {

struct RadioEvent {
    enum class Kind : uint8_t {
        None,  // Until the first message
        Tx,
        TxTune,  // Transmits the tune carrier
        Rx,
        If,     // value: P8, 1 while transmitting
        Tuner,  // value: P3 of AC, 1 while tuning
        // value: dots, 0 to 30
        MainMeter,  // SM: S on receive, power on transmit
        Swr,
        Compression,
        Alc,
    };
    Kind kind = Kind::None;
    uint8_t value = 0;
};

}  // namespace radio
