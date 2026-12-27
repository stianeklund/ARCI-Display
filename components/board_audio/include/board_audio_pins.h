#pragma once

#include <array>

// The pins of codec and amplifier, from the board schematic of the ESP32-P4-WIFI6. No ESP-IDF headers.
namespace board_audio {

inline constexpr int kMclkPin = 13;
inline constexpr int kBclkPin = 12;
inline constexpr int kWsPin = 10;
inline constexpr int kDataOutPin = 9;    // To the codec
inline constexpr int kDataInPin = 11;    // From the codec
inline constexpr int kAmplifierPin = 53;  // Active high

inline constexpr std::array kPins = {kMclkPin, kBclkPin, kWsPin, kDataOutPin, kDataInPin, kAmplifierPin};

}  // namespace board_audio
