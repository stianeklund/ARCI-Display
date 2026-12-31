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
    TxWave,     // From here only in a build with the client of a radio unit, whose sound these rows are about
    Waterfall,  // From here the right column
    SoundGain,  // From here how the picture is drawn. The strip on the main screen changes these too
    SoundContrast,
    SoundAveraging,
    SoundFlatten,
    SoundCleaning,
    SoundSpeed,
};

struct MeterValues {
    MetersAtTop meters_at_top = MetersAtTop::Three;
    bool smoothing = true;
    bool peak_hold = false;
    bool pep = true;
    int peak_fall_ms = 100;  // For one of the 30 steps, 10 to 1000
    Waterfall waterfall = Waterfall::Off;
    bool tx_wave = false;
    int sound_gain_db = 0;
    int sound_contrast = kSoundContrastDefault;
    ui::SoundAveraging sound_averaging = ui::SoundAveraging::Off;
    ui::SoundFlatten sound_flatten = ui::SoundFlatten::Auto;
    ui::SoundSpeed sound_speed = ui::SoundSpeed::Fast;
    ui::SoundCleaning sound_cleaning = ui::SoundCleaning::Off;
};

inline constexpr size_t kMeterRows = 13;

// Without the client the page has no rows about the sound, and takes only those before them
PageSpec meters_page(bool client);
std::array<RowValue, kMeterRows> meter_rows(const MeterValues &values);

}  // namespace ui
