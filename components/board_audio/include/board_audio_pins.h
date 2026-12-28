#pragma once

#include <array>

#include "sdkconfig.h"

// The pins of codec and amplifier, from the schematics of the boards
namespace board_audio {

inline constexpr int kMclkPin = 13;
inline constexpr int kBclkPin = 12;
inline constexpr int kWsPin = 10;
inline constexpr int kDataOutPin = 9;    // To the codec
#if CONFIG_P4_BOARD_GUITION_M3_DEV
inline constexpr int kDataInPin = 48;     // From the codec
inline constexpr int kAmplifierPin = 11;  // Active high
#else
inline constexpr int kDataInPin = 11;     // From the codec
inline constexpr int kAmplifierPin = 53;  // Active high
#endif

inline constexpr std::array kPins = {kMclkPin, kBclkPin, kWsPin, kDataOutPin, kDataInPin, kAmplifierPin};

}  // namespace board_audio
