// Settings > Main screen: what it shows and how its meters work
#pragma once

#include <array>

#include "main_screen/main_screen_choices.h"
#include "settings/setting_row.h"

namespace ui {

enum class MainScreenRow : uint8_t {
    SecondVfo,
    Filter,
    Antenna,
    KeyNames,
    MetersAtTop,  // From here the right column
    Smoothing,
    PeakHold,
    Pep,
    PeakFallTime,
};

struct MainScreenValues {
    SecondVfoShown second_vfo_shown = SecondVfoShown::InSplit;
    bool solid_filter = true;
    AntennaTouch antenna_touch = AntennaTouch::ShowOnly;
    MetersAtTop meters_at_top = MetersAtTop::Three;
    KeyNamesShown key_names_shown = KeyNamesShown::Press;
    bool smoothing = true;
    bool peak_hold = false;
    bool pep = true;
    int peak_fall_ms = 100;  // For one of the 30 steps, 10 to 1000
};

PageSpec main_screen_page();
std::array<RowValue, 9> main_screen_rows(const MainScreenValues &values);

}  // namespace ui
