// What the strips offer and what each option sends: MODE, AGC, NR, NB, BAND, FILTER, NOTCH, ANTENNA and
// F-KEYS.
//   Mode            LSB USB CW CW-R FSK FSK-R AM FM, extra: DATA
//   Agc             SLOW FAST OFF
//   NoiseReduction  OFF NR1 NR2
//   NoiseBlanker    OFF NB1 NB2 NB3
//   Notch           OFF AUTO MAN WIDE
//   Filter          A B
//   Band            as kBands, extra: TYPE
//   Antenna         1 to 8 of the antenna server, or ANT 1 and ANT 2 without it or its answer
//   Macros          F1 to F6. ARCI runs the macro of the key. Not before it has told which macros they are
#pragma once

#include <cstdint>
#include <optional>

#include "pick.h"

namespace radio {

struct Choice {
    int chosen = -1;               // -1: none, or not known yet
    std::optional<bool> extra_on;  // DATA. Empty: the mode has none. TYPE is always there
    uint32_t unavailable = 0;      // Bit 0 is the first option. They still answer, with the reason
    // Gives MULTI to the level that belongs to the option in use. Send it when the strip opens. Empty: no level
    const char *open_level = "";

    bool available(int option) const { return (unavailable >> option & 1) == 0; }
};

// Why the strip of this key makes no sense in this mode, for the message line. Null: it can be open
const char *why_not_offered(Touch key, int cat_mode);

Choice choice(Touch key, const ChoiceState &state);

// Locked, on the air and without a link it is refused here too, so the caller needs no check before it
Pick pick(Touch key, int option, const ChoiceState &state);

}  // namespace radio
