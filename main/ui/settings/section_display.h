// Settings > Display: the screen itself, and what the main screen shows
#pragma once

#include <array>

#include "main_screen/main_screen_choices.h"
#include "settings/setting_row.h"

namespace ui {

enum class DisplayRow : uint8_t {
    Brightness,
    ScreenOff,
    WakeOnTransmit,
    Restart,
    SecondVfo,  // From here the right column
    Filter,
    Antenna,
    KeyNames,
};

// The options of DisplayRow::ScreenOff
enum class ScreenOff : uint8_t { After5, After10, After15, After30, Never };

struct DisplayValues {
    int brightness = 100;  // 5 to 100 %
    ScreenOff screen_off = ScreenOff::After15;
    bool wake_on_transmit = true;
    bool on_air = false;
    SecondVfoShown second_vfo_shown = SecondVfoShown::InSplit;
    bool solid_filter = true;
    AntennaTouch antenna_touch = AntennaTouch::ShowOnly;
    KeyNamesShown key_names_shown = KeyNamesShown::Press;
};

PageSpec display_page();
std::array<RowValue, 8> display_rows(const DisplayValues &values);

}  // namespace ui
