// Numbers and names of the radio as text for the screen.
#pragma once

#include <array>
#include <cstdint>

namespace radio {

// Every text ends with a zero: use data()
std::array<char, 13> frequency_text(uint32_t hz);          // 14.195.000
std::array<char, 16> offset_text(int hz);                  // RIT and XIT in kHz: +1.20, or 0. Uses the true minus sign
std::array<char, 4> memory_channel_text(int channel);      // 07, P03, E05 or 120. Empty outside 0 to 999
bool clock_is_set(int64_t utc_seconds);                    // Seconds since 1970, where the clock of the chip starts
std::array<char, 9> clock_text(int64_t utc_seconds);       // --:--:-- until the clock has been set

const char *mode_name(int cat_mode);  // P1 of MD. "---" when it is not a mode
const char *agc_name(int cat_agc);    // P1 of GC. "?" when it is not a state: 3 only turns the AGC on, do not keep it

}  // namespace radio
