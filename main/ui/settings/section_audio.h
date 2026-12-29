// Settings > Audio: the levels of the radio
#pragma once

#include <array>

#include "settings/radio_access.h"

namespace ui {

// The left column is what goes into the radio, the right one what comes out of it
enum class AudioRow : uint8_t { FmMicGain, UsbInput, Acc2Input, UsbOutput, Acc2Output };

struct AudioValues {
    int usb_input = kNotKnown;  // The first four are 0 to 9
    int usb_output = kNotKnown;
    int acc2_input = kNotKnown;
    int acc2_output = kNotKnown;
    int fm_mic_gain = kNotKnown;  // 1 to 3, as the menu of the radio shows it
    RadioAccess radio = {};
};

PageSpec audio_page();
std::array<RowValue, 5> audio_rows(const AudioValues &values);

}  // namespace ui
