// Settings > Display: the screen itself, and what the main screen shows
#pragma once

#include <array>

#include "main_screen/main_screen_choices.h"
#include "settings/setting_row.h"

namespace ui {

enum class DisplayRow : uint8_t {
    Brightness,
    ScreenOff,
    WakeOnTransmit,
    Restart,
    SecondVfo,  // From here the right column
    Filter,
    Antenna,
    KeyNames,
    DeckSize,  // From here on only with the client of a radio unit, whose sound the waterfall shows
    WaterfallColors,
};

// The options of DisplayRow::ScreenOff
enum class ScreenOff : uint8_t { After5, After10, After15, After30, Never };

struct DisplayValues {
    int brightness = 100;  // 5 to 100 %
    ScreenOff screen_off = ScreenOff::After15;
    bool wake_on_transmit = true;
    bool on_air = false;
    SecondVfoShown second_vfo_shown = SecondVfoShown::InSplit;
    bool solid_filter = true;
    AntennaTouch antenna_touch = AntennaTouch::ShowOnly;
    KeyNamesShown key_names_shown = KeyNamesShown::Press;
    Waterfall waterfall = Waterfall::Off;  // The deck size only counts with Waterfall::Small, the colors not without it
    DeckSize deck_size = DeckSize::Slim;
    SoundColors sound_colors = SoundColors::Blue;
};

inline constexpr size_t kDisplayRows = static_cast<size_t>(DisplayRow::WaterfallColors) + 1;

// Without the client the page takes only the rows before DeckSize
PageSpec display_page(bool client);
std::array<RowValue, kDisplayRows> display_rows(const DisplayValues &values);

}  // namespace ui
