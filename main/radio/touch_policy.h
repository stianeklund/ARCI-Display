// What a tap on the main screen does: commands for the radio with the values to show at once, or why it is refused.
#pragma once

#include <array>
#include <cstdint>

#include "vfo_view.h"

namespace radio {

// Everything the function row, the bottom row, the field and the filter can report. Settings is not here: it always opens
enum class Touch : uint8_t {
    Vox,  // Break-in in CW
    Xvtr,
    Tuner,
    Processor,  // The carrier level in CW
    Preamp,
    Attenuator,
    Notch,
    NoiseReduction,
    NoiseBlanker,
    Mode,
    Data,
    Band,
    Agc,
    Split,
    Rit,
    Xit,
    Antenna,
    Filter,
    Frequency,
};

// As the CAT commands and the subjects have them: 0 off and 1 on, where nothing else is said.
// -1 is not known yet: a tap then only asks for the value
struct RadioValues {
    int vox = -1;
    int processor = -1;
    int preamp = -1;
    int attenuator = -1;
    int notch = -1;            // 0 off, 1 auto, 2 manual, 3 manual and wide
    int noise_reduction = -1;  // 0 to 2
    int noise_blanker = -1;    // 0 to 3
    int data = -1;
    int split = -1;
    int rit = -1;
    int xit = -1;
    int antenna = -1;          // 0 is ANT 1, 1 is ANT 2
    int filter = -1;           // 1 is A, 2 is B

    bool operator==(const RadioValues &) const = default;
};

struct TouchState {
    bool link = false;
    bool transmitting = false;
    bool tuning = false;
    bool locked = false;
    int cat_mode = 0;  // P1 of MD, 0: not known yet
    Vfo receive = Vfo::A;
    bool carrier_open = false;  // ARCI's CW carrier level is the value being turned
    RadioValues values;
};

struct TouchResult {
    enum class Kind : uint8_t {
        Nothing,
        Send,
        CloseCarrier,  // RadioModel::close_turned_value() does it, and sends UIMN0; itself
        Locked,
        OnAir,
        LinkLost,
    };
    Kind kind = Kind::Nothing;
    std::array<char, 64> commands = {};  // One message for uart_write_message(). Empty unless kind is Send
    RadioValues values;  // To show at once. The answers to the questions at the end of commands correct them
};

TouchResult touch(Touch touch, const TouchState &state);

const char *refusal_text(TouchResult::Kind kind);  // LOCKED, ON AIR or LINK LOST. Empty when nothing was refused

// The same rules for the lamps. All false while the mode is not known
bool data_available(int cat_mode);
bool processor_available(int cat_mode, bool data);  // Its key is the carrier level in CW, and works there
bool notch_available(int cat_mode);
bool is_cw(int cat_mode);

}  // namespace radio
