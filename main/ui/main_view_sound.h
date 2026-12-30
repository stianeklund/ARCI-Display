// The pictures of the radio's sound: a spectrum with a waterfall below the frequencies, and the waveform of what is sent
// in the place of the small filter. sound_scope draws them past LVGL, straight to the screen, so this opens them when
// the settings ask for one, and stops them whenever something else comes into their place.
#pragma once

#include "lvgl.h"
#include "radio/sound_scale.h"
#include "sound_scope.h"

class MainViewSound {
public:
    void create(lv_obj_t *screen);  // The main screen

    // After every change of the screen, with the filter as the screen shows it, and before the top panel is filled
    void update(const radio::FilterReadings &filter, bool large_filter);

    // The waveform stands where the small filter is
    bool wave_shown() const { return wave_; }

private:
    void follow();  // Ticks only while something of the pictures is open and in sight
    bool may_tick() const;
    void stop();
    void tick();
    void end_wave();
    void close();
    void repaint(const sound_scope::Area &area);

    lv_obj_t *screen_ = nullptr;
    lv_timer_t *timer_ = nullptr;  // Paused while there is nothing to tick
    bool asked_ = false;  // For these places. Without memory it is not asked again
    bool open_ = false;
    bool ticking_ = false;
    bool drawing_spectrum_ = false;  // LVGL has something to draw there
    bool drawing_wave_ = false;
    bool transmit_ = false;
    bool wave_ = false;  // In sight
    sound_scope::Places places_;
    sound_scope::Source source_ = sound_scope::Source::Radio;
    radio::SoundScale scale_;
    radio::RestedScale rested_;
};
