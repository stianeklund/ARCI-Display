// Fills the main screen from the state of the radio, and turns its touches into commands
#pragma once

#include "lvgl.h"

// Creates the screen. Call once: it is never deleted. LVGL task only
lv_obj_t *main_view_create();

// The settings are left: tells ARCI what its SHIFT/WIDTH knob is for now
void main_view_settings_closed();
