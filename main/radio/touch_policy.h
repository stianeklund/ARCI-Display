// What a tap on the main screen does: commands for the radio with the values to show at once, or why it is refused.
#pragma once

#include <array>
#include <cstdint>

#include "vfo_view.h"

namespace radio {

// Everything the function row, the bottom row, the field, the filter and the strips can report. Settings is not here: it
// always opens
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
    Macros,
    Waterfall,  // The strip of the picture of the sound. It sends nothing to the radio
    // What the choice behind Tuner offers
    TunerOff,
    TunerOn,
    Tune,  // Transmits. The only one that does it itself: a macro can too. Refused on air, but stops the tuner while it works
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
    int tuner = -1;            // Bits: 1 in the receive path, 2 in the transmit path, 4 tuning

    bool operator==(const RadioValues &) const = default;
};

struct TouchState {
    bool link = false;          // ARCI is heard
    bool remote_lost = false;   // The call to the radio unit is down. Goes before the rest
    bool transmitting = false;
    bool transmit_known = true;  // False: it could be transmitting now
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
        Open,          // The choice behind this key
        CloseCarrier,  // RadioModel::close_turned_value() does it, and sends UIMN0; itself
        Locked,
        OnAir,
        TransmitUnknown,  // As on air
        NoArci,
        RemoteLost,
    };
    Kind kind = Kind::Nothing;
    std::array<char, 64> commands = {};  // One message for uart_write_message(). Empty unless kind is Send
    RadioValues values;  // To show at once. The answers to the questions at the end of commands correct them
};

TouchResult touch(Touch touch, const TouchState &state);

// Why this key may not work now: the call to the radio unit, ARCI, the lock or a transmission. Else Nothing
TouchResult::Kind refused_now(Touch key, const TouchState &state);

// OnAir or TransmitUnknown when this key must wait for the end of a transmission. Else Nothing
TouchResult::Kind refused_on_air(Touch key, const TouchState &state);

// Whether the choice behind this key can be open now
bool choice_stays_open(Touch key, const TouchState &state);

const char *refusal_text(TouchResult::Kind kind);  // The message for the screen. Empty when nothing was refused

// The same rules for the lamps. All false while the mode is not known
bool data_available(int cat_mode);
bool in_data_mode(int cat_mode, bool data);  // data: the last known DATA. 11 and 12 of IF are DATA by themselves
bool processor_available(int cat_mode, bool data);  // Its key is the carrier level in CW, and works there
bool is_cw(int cat_mode);

// Only the transmit path counts: OFF and ON cannot set the receive path
bool tuner_on(int tuner);

}  // namespace radio
