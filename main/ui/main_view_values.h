// The values of the radio that touches of the main screen depend on and change
#pragma once

#include <optional>

#include "main_screen/main_screen_choices.h"
#include "radio/filter_scale.h"
#include "radio/pick.h"
#include "radio/touch_policy.h"

// split: as the screen shows it, empty when it is not known. It has no subject of its own
radio::TouchState touch_state(std::optional<bool> split);
radio::ChoiceState choice_state(std::optional<bool> split);  // Without last_60m_hz
radio::FilterReadings filter_readings();
ui::LargeFilterOpens large_filter_opens();  // As the user chose it

// As if the radio had reported them, until its answer comes. Without split
void show_at_once(const radio::RadioValues &values);
void show_at_once(const radio::Pick &pick);

// IF also has the mode, RIT and XIT. Puts them where MD, RT and XT go, so that the last message counts
void take_values_of_if();
