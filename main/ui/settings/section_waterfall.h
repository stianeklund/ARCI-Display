// Settings > Waterfall: the picture of the sound. Only a build with sound to show has this page
#pragma once

#include <array>
#include <span>

#include "main_screen/main_screen_choices.h"
#include "settings/setting_row.h"

namespace ui {

enum class WaterfallRow : uint8_t {
    Waterfall,
    DeckSize,
    SoundColors,
    SoundSpeed,
    TxWave,
    ListenView,  // Only in a build with the client, which has the key LISTEN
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

inline constexpr size_t kWaterfallRows = static_cast<size_t>(WaterfallRow::SoundCleaning) + 1;  // At most

// The values of the rows that are there
struct WaterfallShown {
    std::array<RowValue, kWaterfallRows> values;
    size_t count;

    size_t size() const { return count; }
    const RowValue &operator[](size_t place) const { return values[place]; }
    operator std::span<const RowValue>() const { return {values.data(), count}; }
};

// Which row stands at this place of the page. listen: there is the key LISTEN, else its row is left out
constexpr WaterfallRow waterfall_row(int place, bool listen) {
    const bool behind = !listen && place >= static_cast<int>(WaterfallRow::ListenView);
    return static_cast<WaterfallRow>(place + (behind ? 1 : 0));
}

PageSpec waterfall_page(bool listen);
WaterfallShown waterfall_rows(const WaterfallValues &values, bool listen);

}  // namespace ui
