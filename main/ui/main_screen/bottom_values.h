// The settings below the frequency, and how each of them looks. The bottom row and the bottom line both show them.
#pragma once

#include <cstdint>
#include <optional>

#include "main_screen/main_screen_choices.h"
#include "main_screen/radio_state.h"
#include "main_screen/shift_values.h"
#include "theme/palette.h"

namespace ui {

enum class BottomKey : uint8_t { Mode, Band, Agc, Split, Rit, Xit, Antenna };

// Texts are copied. They are shown as they come, only the antenna is cut when it is too long
struct BottomValues {
    RadioState radio = RadioState::Off;  // Off: only the panel is left
    const char *mode = "";
    const char *band = "";     // "20 m", or "–" outside the bands
    const char *agc = "";
    const char *antenna = "";
    AntennaTouch antenna_touch = AntennaTouch::ShowOnly;
    bool data_on = false;       // Adds "-D" to the mode. The radio has no DATA in CW and FSK
    bool agc_available = true;  // Without it a touch still says why
    ShiftValues shifts = {};
};

struct BottomLook {
    enum class Bar : uint8_t { None, Unlit, Lit };

    lv_color_t name_color;
    lv_color_t value_color;
    Bar bar = Bar::None;
    bool triangle = false;
    bool touch = false;
};

// The end of a value, in a colour of its own
struct Suffix {
    const char *text = "";
    lv_color_t color = {};
};

struct BottomLooks {
    BottomLook opens;  // MODE, BAND and the antenna as a touch key
    BottomLook agc;
    BottomLook antenna;  // Only shown
    BottomLook split, rit, xit;
    Suffix data;  // After the mode
};
BottomLooks looks_of(const BottomValues &values);

}  // namespace ui
