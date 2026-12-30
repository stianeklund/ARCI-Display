// The picture of the sound below the frequencies: the received one, and on transmit the sent one. sound_scope draws it
// past LVGL, straight to the screen, so this opens it when the layout with one row is in use, and stops it whenever
// something else comes into its place.
#pragma once

#include "lvgl.h"
#include "radio/sound_scale.h"
#include "sound_scope.h"

class MainViewSound {
public:
    void create(lv_obj_t *screen);  // The main screen

    // After every change of the screen, with the filter as the screen shows it. covered_below: a strip, or what stands in
    // its place, lies over the bottom of the screen
    void update(const radio::FilterReadings &filter, bool covered_below);

private:
    void follow();  // Ticks only while the picture is open and in sight
    void cover(int rows);  // Of the picture, at its bottom
    bool covered() const;
    void tick();
    void close();

    lv_obj_t *screen_ = nullptr;
    lv_timer_t *timer_ = nullptr;  // Paused while there is nothing to tick
    bool asked_ = false;  // For this place. Without memory it is not asked again
    bool open_ = false;
    bool ticking_ = false;
    bool drawing_ = false;  // LVGL has something to draw in the area
    int covered_rows_ = 0;  // Where LVGL draws over it, which it may do at any time
    sound_scope::Place place_;
    sound_scope::Source source_ = sound_scope::Source::Radio;
    bool transmit_ = false;
    radio::SoundScale scale_;
    radio::RestedScale rested_;
};
