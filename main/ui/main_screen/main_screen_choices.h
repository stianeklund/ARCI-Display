// How the main screen looks and what can be touched. The user chooses it in the settings, where the numbers are saved.
#pragma once

#include <cstdint>

namespace ui {

// The other VFO below the main frequency
enum class SecondVfoShown : uint8_t {
    InSplit = 0,
    Always = 1,
};

enum class MetersAtTop : uint8_t {
    OneLarge = 0,  // One meter in the left half. The right half shows the filter, the other meters or the value being turned
    Three = 1,     // S or power, ALC and SWR below each other, with the filter always beside them
};

enum class AntennaTouch : uint8_t {
    ShowOnly = 0,
    TouchKey = 1,  // Opens the strip with the antennas
};

// The macros above the keys F1 to F6 of the console
enum class KeyNamesShown : uint8_t {
    Off = 0,
    Press = 1,
    PressAndHold = 2,  // Two lines, so the settings stand on one line and SPLIT, RIT and XIT beside the second frequency
};

enum class FunctionTouch : uint8_t {
    ShowOnly = 0,  // Only AT can be touched
    TouchKeys = 1,
};

}  // namespace ui
