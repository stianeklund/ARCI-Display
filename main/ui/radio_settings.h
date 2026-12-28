// The settings that are kept in the radio or in ARCI, as the settings screen shows and changes them. Lives on when that
// screen is deleted, so the last change is still sent. LVGL task only.
#pragma once

#include "lvgl.h"
#include "radio/setting_sender.h"
#include "radio_model.h"

class RadioSettings {
public:
    RadioSettings() = default;
    RadioSettings(const RadioSettings &) = delete;
    RadioSettings &operator=(const RadioSettings &) = delete;

    // What to show. -1: not known yet
    int value(radio::RadioSetting setting) const;

    // Shows the new value at once and sends it soon. Nothing happens when it is refused
    radio::Refusal change(radio::RadioSetting setting, int value);

    // The questions of the open section (section_questions.h), or nullptr. They are asked now, and again when only ARCI
    // answers after a gap. With the radio on, RadioModel asks everything then
    void open_section(const char *questions);

    // The callback runs at once, and then each time one of the values changed. It ends with its owner
    void observe(lv_observer_cb_t callback, lv_obj_t *owner);

private:
    static radio::RadioAvailability availability();
    void start();
    void tick();

    radio::SettingSender sender_;
    lv_subject_t changed_ = {};
    lv_timer_t *timer_ = nullptr;  // Stands still when no section is open and nothing is to be sent
    const char *questions_ = nullptr;
    bool ask_ = false;
    bool remote_lost_ = false;
    RadioModel::Answers answers_ = RadioModel::Answers::None;
};

// The one of this program
RadioSettings &radio_settings();
