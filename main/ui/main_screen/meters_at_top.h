// What the top panel of the main screen shows. The user chooses it in the settings, where the number is saved.
#pragma once

#include <cstdint>

namespace ui {

enum class MetersAtTop : uint8_t {
    OneLarge = 0,  // One meter in the left half. The right half shows the filter, the other meters or the value being turned
    Three = 1,     // S or power, ALC and SWR below each other, with the filter always beside them
};

}  // namespace ui
