// Settings > Audio levels
#pragma once

#include <array>

#include "settings/radio_access.h"

namespace ui {

enum class AudioRow : uint8_t { UsbInput, UsbOutput, Acc2Input, Acc2Output, FmMicGain };

struct AudioValues {
    int usb_input = kNotKnown;  // The first four are 0 to 9
    int usb_output = kNotKnown;
    int acc2_input = kNotKnown;
    int acc2_output = kNotKnown;
    int fm_mic_gain = kNotKnown;  // 1 to 3, as the menu of the radio shows it
    RadioAccess radio = {};
};

std::span<const RowSpec> audio_specs();
std::array<RowValue, 5> audio_rows(const AudioValues &values);

}  // namespace ui
