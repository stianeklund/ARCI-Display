// Settings > Meters
#pragma once

#include <array>

#include "settings/setting_row.h"

namespace ui {

enum class MetersRow : uint8_t { Smoothing, PeakHold, Pep, PeakFallTime };

struct MetersValues {
    bool smoothing = true;
    bool peak_hold = false;
    bool pep = true;
    int peak_fall_ms = 100;  // For one of the 30 steps, 10 to 1000
};

std::span<const RowSpec> meters_specs();
std::array<RowValue, 4> meters_rows(const MetersValues &values);

}  // namespace ui
