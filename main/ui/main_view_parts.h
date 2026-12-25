// What the radio, the antenna switch and the macros say, as the data of the parts of the main screen.
// Each function fills one part. Values that are not known yet are shown as off, or as a dash
#pragma once

#include "main_screen/main_screen.h"

ui::RadioState radio_state();

void show_top(ui::MainScreen &screen);
// split: as it was set by touch, until the radio reports it
void show_field(ui::MainScreen &screen, bool split);
void show_functions(ui::MainScreen &screen);
void show_bottom(ui::MainScreen &screen, bool split);
void show_key_names(ui::MainScreen &screen);

// Whether the antenna server chooses the antenna, and whether it is connected. Nobody tells when these change
struct AntennaSwitch {
    bool in_use = false;
    bool connected = false;
    bool operator==(const AntennaSwitch &) const = default;
};
AntennaSwitch antenna_switch();
