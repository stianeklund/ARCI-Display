// Settings > CW and > Audio in a build with the client of a radio unit: the rows of the radio, the keyer speed, which
// the display keys with too, and what the display itself plays, takes and keys.
#pragma once

#include <array>

#include "settings/remote_data.h"
#include "settings/section_audio.h"
#include "settings/section_cw.h"

namespace ui {

// SidetoneToPc is the last one, and only there if the firmware has the USB sound card
enum class CwClientRow : uint8_t {
    KeyerSpeed,
    KeyJack,
    FilterFollows,
    Sidetone,  // From here the right column
    Pitch,
    DisplaySidetone,
    SidetonePitch,
    SidetoneToPc,
};
inline constexpr size_t kCwClientRows = 8;  // At most
// The keys of "KEY jack", one row over PaddleReverse and StraightKey
enum class KeyJack : uint8_t { Paddle, Reverse, Straight };

// ListenUsb is the last one, and only there if the firmware has the USB sound card
enum class AudioClientRow : uint8_t {
    MicGain,
    FmMicGain,
    UsbInput,
    Acc2Input,
    FullDuplex,
    PttOffMute,
    SpeakerVolume,  // From here the right column
    UsbOutput,
    Acc2Output,
    ListenView,
    ListenSpeaker,
    ListenUsb,
};
inline constexpr size_t kAudioClientRows = 12;  // At most

// The values of the rows that are there
struct CwClientRows {
    std::array<RowValue, kCwClientRows> values = {};
    size_t count = 0;

    size_t size() const { return count; }
    const RowValue &operator[](size_t row) const { return values[row]; }
    operator std::span<const RowValue>() const { return {values.data(), count}; }
};

PageSpec cw_client_page(bool usb_sound);
CwClientRows cw_client_rows(const CwValues &radio, const RemoteData &client);

PageSpec audio_client_page(bool usb_sound);
std::array<RowValue, kAudioClientRows> audio_client_rows(const AudioValues &radio, const RemoteData &client);

}  // namespace ui
