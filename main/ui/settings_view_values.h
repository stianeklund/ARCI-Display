// What the settings, the radio, the antenna switch and the macros say, as the data of the sections
#pragma once

#include "settings/settings_screen.h"

ui::RadioAccess radio_access();
ui::StateMark state_mark();

void show_section(ui::SettingsScreen &screen, ui::Section section);
