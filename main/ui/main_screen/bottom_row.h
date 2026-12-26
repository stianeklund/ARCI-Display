// The settings below the frequency: MODE, DATA, BAND, AGC, the antenna in use, SPLIT, RIT and XIT.
#pragma once

#include <optional>

#include "main_screen/bottom_field.h"
#include "main_screen/main_screen_choices.h"
#include "main_screen/radio_state.h"

namespace ui {

// Texts are copied. They are shown as they come, only the antenna is cut when it is too long
struct BottomRowValues {
    RadioState radio = RadioState::Off;  // Off: only the panel is left
    const char *mode = "";
    const char *band = "";     // "20 m", or "–" outside the bands
    const char *agc = "";
    const char *antenna = "";
    AntennaTouch antenna_touch = AntennaTouch::ShowOnly;
    bool data_available = false;
    bool agc_available = true;  // Without it a touch still says why
    // Empty until the radio has told it
    std::optional<bool> data = {};
    std::optional<bool> split = {};
    std::optional<bool> rit = {};
    std::optional<bool> xit = {};
    const char *split_offset = "";  // Shown when split is on
    const char *offset = "";        // Shown when RIT or XIT is on
};

class BottomRow : public Part {
public:
    void create(lv_obj_t *screen, Callback<BottomKey> on_press);
    void show(const BottomRowValues &values);

private:
    void draw(Painter &) const override {}

    BottomField mode_, data_, band_, agc_, split_, rit_, xit_;
    BottomField antenna_, antenna_key_;  // One of them is there
    bool link_ = true;
};

}  // namespace ui
