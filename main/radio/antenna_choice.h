// The choice of an antenna: one of the eight of the antenna server, or ANT 1 and ANT 2 of the radio
// when it is not used or does not answer.
#pragma once

#include <cstdint>
#include <optional>

#include "pick.h"

namespace radio {

// The first digit of AN: '1' is ANT 1 and '2' is ANT 2. Kenwood's reference says 0 and 1, but the radio does not do that.
// In the display 0 is ANT 1 and 1 is ANT 2
inline constexpr int kFirstConnectorNumber = 1;

// Nothing for '9' (no change) and for what is not a connector
constexpr std::optional<int> connector_of(char digit) {
    const int connector = digit - '0' - kFirstConnectorNumber;
    return connector == 0 || connector == 1 ? std::optional(connector) : std::nullopt;
}

inline constexpr int kServerAntennas = 8;
inline constexpr char kNotSwitched[] = "NOT SWITCHED";  // The server did not get the antenna that was asked for

int antenna_in_use(const ChoiceState &state);               // The place in the strip, -1: none, or not known
uint32_t antennas_not_available(const ChoiceState &state);  // As Choice::unavailable

Pick pick_antenna(int option, const ChoiceState &state);

}  // namespace radio
