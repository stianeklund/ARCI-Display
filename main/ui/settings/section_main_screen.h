// Settings > Main screen
#pragma once

#include <array>

#include "main_screen/meters_at_top.h"
#include "settings/setting_row.h"

namespace ui {

enum class MainScreenRow : uint8_t { Filter, MetersAtTop };

struct MainScreenValues {
    bool filled_filter = false;
    MetersAtTop meters_at_top = MetersAtTop::Three;
};

std::span<const RowSpec> main_screen_specs();
std::array<RowValue, 2> main_screen_rows(const MainScreenValues &values);

}  // namespace ui
