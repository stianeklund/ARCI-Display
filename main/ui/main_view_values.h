// The values of the radio that a tap on the main screen depends on and changes
#pragma once

#include <optional>

#include "radio/touch_policy.h"

// split: as the screen shows it, empty when it is not known. It has no subject of its own
radio::TouchState touch_state(std::optional<bool> split);

// As if the radio had reported them, until its answer comes. Without split
void show_at_once(const radio::RadioValues &values);

// IF also has the mode, RIT and XIT. Puts them where MD, RT and XT go, so that the last message counts
void take_values_of_if();
