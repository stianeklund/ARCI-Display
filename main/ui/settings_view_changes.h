// The changes made on the settings screen
#pragma once

#include <cstdint>

#include "screensaver.h"
#include "settings/settings_frame.h"

// Puts the new value of a row to work and saves it. Or tells why that cannot be done now.
// Not for Macros, and not for DisplayRow::Restart
ui::Reason change_setting(ui::Section section, int row, int value);

// In the order of ui::ScreenOff
inline constexpr screensaver_timeout_t kScreenOffTimes[] = {SCREENSAVER_5_MIN, SCREENSAVER_10_MIN, SCREENSAVER_15_MIN,
                                                            SCREENSAVER_30_MIN, SCREENSAVER_DISABLED};

// The brightness is kept as a level up to 255, and shown as 5 to 100 %
int brightness_percent(uint8_t level);
