#pragma once

#include <cstdint>

#include "esp_lcd_types.h"

namespace screen_dump {

// Takes a picture of the screen every after_ms, as many times as told. With step 2 every second pixel of both
// directions: 640x360, about a minute in the log. With step 1 all: 1280x720, about four minutes, and 1.8 MB of PSRAM.
// Hold the LVGL lock
void start(esp_lcd_panel_handle_t panel, uint32_t after_ms, int step = 2, int times = 1);

}  // namespace screen_dump
