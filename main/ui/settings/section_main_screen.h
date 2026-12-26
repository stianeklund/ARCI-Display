// Settings > Main screen
#pragma once

#include <array>

#include "main_screen/main_screen_choices.h"
#include "settings/setting_row.h"

namespace ui {

enum class MainScreenRow : uint8_t { Filter, Antenna, MetersAtTop, KeyNames, LargeFilter, Functions };

struct MainScreenValues {
    bool filled_filter = false;
    AntennaTouch antenna_touch = AntennaTouch::ShowOnly;
    MetersAtTop meters_at_top = MetersAtTop::Three;
    KeyNamesShown key_names_shown = KeyNamesShown::Press;
    LargeFilterOpens large_filter_opens = LargeFilterOpens::ByKnobOrTap;
    FunctionTouch function_touch = FunctionTouch::TouchKeys;
};

std::span<const RowSpec> main_screen_specs();
std::array<RowValue, 6> main_screen_rows(const MainScreenValues &values);

}  // namespace ui
