// A stand-in for sound_scope, which only runs on the display. It draws nothing and records what it is asked.
#pragma once

#include "sound_scope.h"

struct MadeUpSoundScope {
    bool has_memory = true;
    int opens = 0, closes = 0, pauses = 0, ticks = 0;
    int ticks_not_open = 0;  // The component does not allow them
    bool open = false;
    bool drawing = false;    // From a tick until a pause: LVGL must leave the area alone
    sound_scope::Place place;  // Of the last open
    sound_scope::Look look;    // Of the last tick
};

extern MadeUpSoundScope scope;
