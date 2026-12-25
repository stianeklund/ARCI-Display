// Settings > Display
#pragma once

#include <array>

#include "settings/setting_row.h"

namespace ui {

enum class DisplayRow : uint8_t { Brightness, ScreenOff, WakeOnTransmit, Restart };

// The options of DisplayRow::ScreenOff
enum class ScreenOff : uint8_t { After5, After10, After15, After30, Never };

struct DisplayValues {
    int brightness = 100;  // 5 to 100 %
    ScreenOff screen_off = ScreenOff::After15;
    bool wake_on_transmit = true;
    bool on_air = false;
};

std::span<const RowSpec> display_specs();
std::array<RowValue, 4> display_rows(const DisplayValues &values);

}  // namespace ui
