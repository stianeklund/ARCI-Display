// A stand-in for sound_scope, which only runs on the display. It draws nothing and records what it is asked.
#pragma once

#include "sound_scope.h"

struct MadeUpSoundScope {
    bool has_memory = true;
    int opens = 0, closes = 0, pauses = 0, ticks = 0;
    int ticks_not_open = 0;     // The component does not allow them
    int ticks_for_nothing = 0;  // Nothing of it was in sight, or a waveform without a place for it
    bool open = false;
    bool drawing_spectrum = false, drawing_wave = false;  // From a tick until a pause: LVGL must leave the place alone
    sound_scope::Places places;                           // Of the last open
    sound_scope::Look look;                               // Of the last tick
    void (*drew)(const sound_scope::Area &area) = nullptr;  // Told each place a tick draws into
};

extern MadeUpSoundScope scope;
