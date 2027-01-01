// Settings > Display: the screen itself, what the main screen shows, and how its meters work
#pragma once

#include <array>

#include "main_screen/main_screen_choices.h"
#include "settings/setting_row.h"

namespace ui {

enum class DisplayRow : uint8_t {
    Brightness,
    ScreenOff,
    WakeOnTransmit,
    SecondVfo,
    Filter,
    Antenna,
    KeyNames,
    MetersAtTop,  // From here the right column
    BesideFilter,
    Smoothing,
    PeakHold,
    Pep,
    PeakFallTime,
};

// The options of DisplayRow::ScreenOff
enum class ScreenOff : uint8_t { After5, After10, After15, After30, Never };

struct DisplayValues {
    int brightness = 100;  // 5 to 100 %
    ScreenOff screen_off = ScreenOff::After15;
    bool wake_on_transmit = true;
    SecondVfoShown second_vfo_shown = SecondVfoShown::InSplit;
    bool solid_filter = true;
    AntennaTouch antenna_touch = AntennaTouch::ShowOnly;
    KeyNamesShown key_names_shown = KeyNamesShown::Press;
    MetersAtTop meters_at_top = MetersAtTop::Three;
    BesideFilter beside_filter = BesideFilter::Signal;
    bool frequency_at_top = false;  // Waterfall LARGE, chosen on its own page: no room beside the filter
    bool smoothing = true;
    bool peak_hold = false;
    bool pep = true;
    int peak_fall_ms = 100;  // For one of the 30 steps, 10 to 1000
};

inline constexpr size_t kDisplayRows = static_cast<size_t>(DisplayRow::PeakFallTime) + 1;

PageSpec display_page();
std::array<RowValue, kDisplayRows> display_rows(const DisplayValues &values);

}  // namespace ui
