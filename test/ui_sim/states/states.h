// The values of a named state of the UI, the same as in the design.
#pragma once

#include <span>

#include "main_screen/large_filter_layout.h"
#include "main_screen/main_screen.h"

// The choices of the user stand before the name of a state: "Large_Antenna_key_SSB_receive"
struct MainScreenChoices {
    ui::MetersAtTop meters_at_top = ui::MetersAtTop::Three;      // Large_
    ui::AntennaTouch antenna_touch = ui::AntennaTouch::ShowOnly;  // Antenna_key_
    ui::SecondVfoShown second_vfo_shown = ui::SecondVfoShown::InSplit;  // Second_always_
    ui::KeyNamesShown key_names_shown = ui::KeyNamesShown::Press;  // Names_off_, Names_held_
    ui::FunctionTouch function_touch = ui::FunctionTouch::TouchKeys;  // Functions_shown_
};
MainScreenChoices choices_of(const char *state);
const char *without_choices(const char *state);

struct MainScreenState {
    ui::KeyNamesShown key_names_shown = ui::KeyNamesShown::Press;
    ui::TopPanelData top;
    ui::FieldData field;
    ui::FunctionRowValues functions;
    ui::BottomValues bottom;
    ui::KeyNamesValues key_names;
    ui::StripData strip;
    ui::LargeFilterData large_filter;
};
MainScreenState main_screen_state(const char *state);
void show_main_screen(ui::MainScreen &screen, const MainScreenState &state);

// Of a state without choices
ui::TopPanelData top_panel_state(const char *state);
ui::FieldData field_state(const char *state);
ui::FunctionRowValues function_row_state(const char *state);
ui::BottomValues bottom_row_state(const char *state);
ui::KeyNamesValues key_names_state(const char *state);
ui::StripData strip_state(const char *state);
bool strip_open(const char *state);
ui::LargeFilterData large_filter_state(const char *state);

// Every state of the main screen that has a picture in reference/
extern const std::span<const char *const> kMainScreenStates;
void show_main_screen(ui::MainScreen &screen, const char *state);  // With its message
void show_settings(lv_obj_t *screen, const char *state);
bool show_macros(lv_obj_t *screen, const char *state);  // False when it is another state
