// The user's settings: loads and applies them at the start, and holds them while the display runs.
// LVGL task only.
#pragma once

#include "settings_storage.h"

// Call it once, before any screen is built: screens take the values from here and from the subjects
void settings_boot(void);

// The settings as they are now. Who changes one also puts it to work, and then calls settings_in_use_save()
user_settings_t &settings_in_use(void);

// Returns at once: the flash is written in the background
void settings_in_use_save(void);
