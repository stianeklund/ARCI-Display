// The sound as a picture: a spectrum curve or a waveform above a waterfall. The picture goes past LVGL straight to the
// screen, because LVGL would take a third of a core for it. This component is for the ESP32-P4 display with the OpenRRC
// client; a program on a PC implements this header itself.
// Everything but start() belongs to the LVGL task.
#pragma once

#include "esp_err.h"
#include "esp_lcd_types.h"
#include "sound_scope_types.h"

namespace sound_scope {

// Once, after the panel is up. Allocates nothing
void start(esp_lcd_panel_handle_t panel);

// The picture begins empty. The first call allocates, later calls reuse that memory. False when there is no memory:
// nothing is shown then
bool open(const Place &place);

// Takes the sound since the last call and shows it. At the screen's rate while something of it is in sight
void tick(const Look &look);

// Returns when nothing is on its way to the screen any more, so that LVGL can draw there. Call it before another
// screen or anything else covers a picture, then stop calling tick()
void pause();

// As pause(), and the sound is no longer collected
void close();

}  // namespace sound_scope
