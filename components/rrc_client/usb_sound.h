#pragma once

#include <cstdint>

#include "board_audio_format.h"
#include "client_ports.h"
#include "usb_audio.h"

namespace rrc {

// The display as the PC's sound card, so far one way: the PC gets the radio's sound, all of it or through the
// listening filter. With CONFIG_RRC_USB_AUDIO; without it these do nothing (usb_sound_off.cpp).
class UsbSound {
public:
    // What the log line shows beside USB's own figures
    struct Report {
        uint32_t speaker_underruns = 0;
        uint32_t mic_overruns = 0;
        ReceiveStats received;
    };

    UsbSound() = default;
    UsbSound(const UsbSound &) = delete;
    UsbSound &operator=(const UsbSound &) = delete;

    // Once, before the audio task runs. A failure is logged and leaves everything else as it is
    void start();
    // Audio task, once for every block of the codec. Does not wait
    void block(const board_audio::Block &sound);
    // Every 10 s from one task: logs a line while the PC has a stream open
    void report(const Report &report);

private:
    usb_audio::UsbAudio usb_;
    bool running_ = false;  // Set before the audio task starts
};

}  // namespace rrc
