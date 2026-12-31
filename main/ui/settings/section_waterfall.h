// Settings > Waterfall: the picture of the sound of a radio unit. Only a build with the client has this page
#pragma once

#include <array>

#include "main_screen/main_screen_choices.h"
#include "settings/setting_row.h"

namespace ui {

enum class WaterfallRow : uint8_t {
    Waterfall,
    DeckSize,
    SoundColors,
    SoundSpeed,
    TxWave,
    ListenView,
    SoundGain,  // From here the right column. The strip on the main screen changes these too
    SoundContrast,
    SoundAveraging,
    SoundFlatten,
    SoundCleaning,
};

struct WaterfallValues {
    Waterfall waterfall = Waterfall::Off;  // The deck size only counts with Waterfall::Small
    DeckSize deck_size = DeckSize::Slim;
    SoundColors sound_colors = SoundColors::Blue;
    ui::SoundSpeed sound_speed = ui::SoundSpeed::Fast;
    bool tx_wave = false;
    ui::ListenView listen_view = ui::ListenView::Wide;  // Also how far the radio is opened for listening
    int sound_gain_db = 0;
    int sound_contrast = kSoundContrastDefault;
    ui::SoundAveraging sound_averaging = ui::SoundAveraging::Off;
    ui::SoundFlatten sound_flatten = ui::SoundFlatten::Auto;
    ui::SoundCleaning sound_cleaning = ui::SoundCleaning::Off;
};

inline constexpr size_t kWaterfallRows = static_cast<size_t>(WaterfallRow::SoundCleaning) + 1;

PageSpec waterfall_page();
std::array<RowValue, kWaterfallRows> waterfall_rows(const WaterfallValues &values);

}  // namespace ui
