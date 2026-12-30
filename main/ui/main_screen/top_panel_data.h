// Everything the top panel shows, however its meters are arranged.
#pragma once

#include "main_screen/filter_box.h"
#include "main_screen/gain_pair.h"
#include "main_screen/meter_block.h"
#include "main_screen/main_screen_choices.h"
#include "main_screen/radio_state.h"
#include "main_screen/turned_value.h"

namespace ui {

struct TopPanelData {
    RadioState radio = RadioState::Off;
    bool remote_lost = false;  // Why there is no link: the call to the radio unit, not ARCI
    MetersAtTop meters_at_top = MetersAtTop::Three;
    bool processor = false;  // Adds the COMP meter on transmit
    MeterBlock::Values meters;
    const char *clock = "";
    FilterBox::Values filter;  // graph.dimmed is decided here
    bool tx_wave = false;  // The waveform of the sent sound stands where the filter's picture is. Only beside three meters
    GainPair::Values gains;
    const TurnedValue *turned = nullptr;  // The value for the hand, unless the large filter shows it
    bool large_filter_open = false;
    bool macros_key = false;  // The word F-KEYS. Only beside one large meter
    bool strip_open = false;  // A choice is open below: the panel does not react to touch
};

}  // namespace ui
