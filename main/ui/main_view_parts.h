// What the radio, the antenna switch and the macros say, as the data of the parts of the main screen.
// Each function fills one part. Values that are not known yet are shown as off, or as a dash
#pragma once

#include <optional>

#include "main_screen/main_screen.h"
#include "radio/touch_policy.h"

ui::RadioState radio_state();

// strip_open: with a choice in show_strip()
void show_top(ui::MainScreen &screen, bool strip_open);
// split: as it was set by touch, until the radio reports it. Empty when it is not known
void show_field(ui::MainScreen &screen, std::optional<bool> split, bool strip_open);
void show_functions(ui::MainScreen &screen, bool strip_open);
void show_bottom(ui::MainScreen &screen, std::optional<bool> split);
void show_key_names(ui::MainScreen &screen);
// choice: the key it belongs to, or nothing to close it
void show_strip(ui::MainScreen &screen, std::optional<radio::Touch> choice);
radio::Touch touch_of_option(int option);  // Of the strip, from the left

// Whether the antenna server chooses the antenna, and whether it is connected. Nobody tells when these change
struct AntennaSwitch {
    bool in_use = false;
    bool connected = false;
    bool operator==(const AntennaSwitch &) const = default;
};
AntennaSwitch antenna_switch();
