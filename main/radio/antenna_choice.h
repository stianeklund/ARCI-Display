// The choice of an antenna: one of the eight of the antenna server, or ANT 1 and ANT 2 of the radio
// when it is not used or does not answer.
#pragma once

#include <cstdint>

#include "pick.h"

namespace radio {

inline constexpr int kServerAntennas = 8;
inline constexpr char kNotSwitched[] = "NOT SWITCHED";  // The server did not get the antenna that was asked for

int antenna_in_use(const ChoiceState &state);               // The place in the strip, -1: none, or not known
uint32_t antennas_not_available(const ChoiceState &state);  // As Choice::unavailable

Pick pick_antenna(int option, const ChoiceState &state);

}  // namespace radio
