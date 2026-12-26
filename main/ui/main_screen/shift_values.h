// What moves the transmit or the receive frequency away from the one that is shown: split, RIT and XIT.
#pragma once

#include <optional>

#include "main_screen/main_screen_choices.h"

namespace ui {

// Texts are copied by the parts that get them
struct ShiftValues {
    // Empty until the radio has told it
    std::optional<bool> split = {};
    std::optional<bool> rit = {};
    std::optional<bool> xit = {};
    const char *split_offset = "";  // Shown when split is on
    const char *offset = "";        // Shown when RIT or XIT is on
    FunctionTouch touch = FunctionTouch::TouchKeys;
};

}  // namespace ui
