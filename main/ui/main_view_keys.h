// Which key of the main screen means which touch for the rules.
#pragma once

#include "main_screen/main_screen.h"
#include "radio/touch_policy.h"

radio::Touch touch_of(ui::FunctionKey key);
radio::Touch touch_of(ui::BottomKey key);
