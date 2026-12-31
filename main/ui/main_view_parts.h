// What the radio, the antenna switch and the macros say, as the data of the parts of the main screen.
// Each function fills one part. Values that are not known yet are shown as off, or as a dash
#pragma once

#include <optional>

#include "main_screen/main_screen.h"
#include "main_view_filter.h"

ui::RadioState radio_state();
ui::KeyNamesShown key_names_shown();
ui::Waterfall waterfall_shown();  // Off in a build without the client of a radio unit, whose sound it shows
ui::MetersAtTop meters_at_top();
ui::DeckSize deck_size();

// strip_open: with a choice in the strip
void show_top(ui::MainScreen &screen, const MainViewFilter &filter, bool strip_open);
void show_meters(ui::MainScreen &screen);  // Only these of the top panel
// split: as it was set by touch, until the radio reports it. Empty when it is not known
// typed: a frequency that is being typed. Null: none
void show_field(ui::MainScreen &screen, std::optional<bool> split, const char *typed, bool strip_open);
void show_functions(ui::MainScreen &screen, bool strip_open);
void show_bottom(ui::MainScreen &screen, std::optional<bool> split);
void show_key_names(ui::MainScreen &screen);

// Whether the antenna server chooses the antenna, and whether it is connected. Nobody tells when these change
struct AntennaSwitch {
    bool in_use = false;
    bool connected = false;
    bool chooses() const { return in_use && connected; }  // As radio::AntennaServer
    bool operator==(const AntennaSwitch &) const = default;
};
AntennaSwitch antenna_switch();
