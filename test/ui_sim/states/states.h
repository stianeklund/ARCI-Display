// Each part of the UI fills itself with the values of a named state, the same as in the design.
#pragma once

#include "lvgl.h"

void show_top_panel(lv_obj_t *screen, const char *state);
void show_field(lv_obj_t *screen, const char *state);
void show_rows(lv_obj_t *screen, const char *state);  // Function words, bottom row and names of F1 to F6
void show_settings(lv_obj_t *screen, const char *state);
