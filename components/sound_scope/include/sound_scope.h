// The sound of the radio as a picture: a spectrum curve above a waterfall, or a waveform while transmitting. The picture
// goes past LVGL straight to the screen, because LVGL would take a third of a core for it. Only for the ESP32-P4 display
// with the OpenRRC client. Everything but start() belongs to the LVGL task.
#pragma once

#include "esp_err.h"
#include "esp_lcd_types.h"
#include "sound_scope_types.h"

namespace sound_scope {

// Once, after the panel is up. Allocates nothing
void start(esp_lcd_panel_handle_t panel);

// The picture begins empty. The first call allocates, once for all areas; later calls reuse that memory. False when
// there is no memory: nothing is shown then
bool open(const Area &area);

// Takes the sound since the last call and shows it. Every 33 ms while the area is in sight
void tick(const Look &look);

// Returns when nothing is on its way to the screen any more, so that LVGL can draw there. Call it before another
// screen or anything else covers the area, then stop calling tick()
void pause();

// As pause(), and the sound is no longer collected
void close();

}  // namespace sound_scope
