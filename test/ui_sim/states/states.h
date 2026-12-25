// The values of a named state of the UI, the same as in the design.
#pragma once

#include <span>

#include "main_screen/large_filter_layout.h"
#include "main_screen/main_screen.h"

// "Large_" before the name of a state shows it with one large meter at the top. Only the top panel differs
bool with_large_meter(const char *state);
const char *without_large_meter(const char *state);

ui::TopPanelData top_panel_state(const char *state);
ui::FieldData field_state(const char *state);
ui::FunctionRowValues function_row_state(const char *state);
ui::BottomRowValues bottom_row_state(const char *state);
ui::KeyNamesValues key_names_state(const char *state);
ui::StripData strip_state(const char *state);
bool strip_open(const char *state);
ui::LargeFilterData large_filter_state(const char *state);

// Every state of the main screen that has a picture in reference/
extern const std::span<const char *const> kMainScreenStates;
void show_main_screen(ui::MainScreen &screen, const char *state);
void show_settings(lv_obj_t *screen, const char *state);
bool show_macros(lv_obj_t *screen, const char *state);  // False when it is another state
