// Settings > Audio: the levels of the radio
#pragma once

#include <array>

#include "main_screen/main_screen_choices.h"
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
    // Of the display, not the radio: only the page of a build with the client has rows for them
    ListenSound listen_speaker = ListenSound::Filtered;
    ListenSound listen_usb = ListenSound::Wide;
    ListenView listen_view = ListenView::Wide;
};

PageSpec audio_page();
std::array<RowValue, 5> audio_rows(const AudioValues &values);

}  // namespace ui
