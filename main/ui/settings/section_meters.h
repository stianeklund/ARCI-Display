// Settings > Meters & waterfall: how the meters work, and the waterfall of the sound of a radio unit
#pragma once

#include <array>

#include "main_screen/main_screen_choices.h"
#include "settings/setting_row.h"

namespace ui {

enum class MeterRow : uint8_t {
    MetersAtTop,
    Smoothing,
    PeakHold,
    Pep,
    PeakFallTime,
    Waterfall,  // From here the right column, only in a build with the client of a radio unit, whose sound it shows
    TxWave,
};

struct MeterValues {
    MetersAtTop meters_at_top = MetersAtTop::Three;
    bool smoothing = true;
    bool peak_hold = false;
    bool pep = true;
    int peak_fall_ms = 100;  // For one of the 30 steps, 10 to 1000
    Waterfall waterfall = Waterfall::Off;
    bool tx_wave = false;
};

inline constexpr size_t kMeterRows = 7;

// Without the client the page has no rows for the waterfall, and takes only those before them
PageSpec meters_page(bool client);
std::array<RowValue, kMeterRows> meter_rows(const MeterValues &values);

}  // namespace ui
