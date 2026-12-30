// Settings > Main screen: what it shows and how its meters work
#pragma once

#include <array>

#include "main_screen/main_screen_choices.h"
#include "settings/setting_row.h"

namespace ui {

enum class MainScreenRow : uint8_t {
    SecondVfo,
    Filter,
    Antenna,
    KeyNames,
    Waterfall,    // Only in a build with the client of a radio unit, whose received sound it shows
    MetersAtTop,  // From here the right column
    Smoothing,
    PeakHold,
    Pep,
    PeakFallTime,
};

struct MainScreenValues {
    SecondVfoShown second_vfo_shown = SecondVfoShown::InSplit;
    bool solid_filter = true;
    AntennaTouch antenna_touch = AntennaTouch::ShowOnly;
    MetersAtTop meters_at_top = MetersAtTop::Three;
    KeyNamesShown key_names_shown = KeyNamesShown::Press;
    bool smoothing = true;
    bool peak_hold = false;
    bool pep = true;
    int peak_fall_ms = 100;  // For one of the 30 steps, 10 to 1000
    bool waterfall = false;
};

inline constexpr size_t kMainScreenRows = 10;  // At most

// The values of the rows that are there
struct MainScreenRows {
    std::array<RowValue, kMainScreenRows> values = {};
    size_t count = 0;

    size_t size() const { return count; }
    const RowValue &operator[](size_t row) const { return values[row]; }
    operator std::span<const RowValue>() const { return {values.data(), count}; }
};

// Which row stands at this place of the page. Without the client there is no Waterfall
constexpr MainScreenRow main_screen_row(int place, bool client) {
    const bool behind = !client && place >= static_cast<int>(MainScreenRow::Waterfall);
    return static_cast<MainScreenRow>(place + behind);
}

PageSpec main_screen_page(bool client);
MainScreenRows main_screen_rows(const MainScreenValues &values, bool client);

}  // namespace ui
