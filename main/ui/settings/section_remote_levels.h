// Settings > CW and > Audio in a build with the client of a radio unit: the rows of the radio, the keyer speed, which
// the display keys with too, and what the display itself plays, takes and keys.
#pragma once

#include <algorithm>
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

// In the order of the full page: the left column is the display's own, the right one the radio's, so that the two are not
// taken for each other. PcUsbVolume and ListenPcUsb are only there if the firmware has the USB sound card
enum class AudioClientRow : uint8_t {
    SpeakerVolume,
    PcUsbVolume,
    MicGain,
    ListenSpeaker,
    ListenPcUsb,
    FullDuplex,
    PttOffMute,
    FmMicGain,  // From here the right column
    RadioUsbOutput,
    RadioUsbInput,
    Acc2Output,
    Acc2Input,
};
inline constexpr size_t kAudioClientRows = 12;  // At most

// The rows that a page has, in their order. A row is touched and remembered by its place among them
struct AudioClientList {
    std::array<AudioClientRow, kAudioClientRows> rows = {};
    size_t count = 0;

    constexpr size_t place(AudioClientRow row) const {
        return static_cast<size_t>(std::find(rows.begin(), rows.begin() + count, row) - rows.begin());
    }
};

constexpr AudioClientList audio_client_list(bool usb_sound) {
    AudioClientList list;
    for (size_t i = 0; i < kAudioClientRows; i++) {
        const auto row = static_cast<AudioClientRow>(i);
        if (!usb_sound && (row == AudioClientRow::PcUsbVolume || row == AudioClientRow::ListenPcUsb)) continue;
        list.rows[list.count++] = row;
    }
    return list;
}

// The values of the rows that are there
template <size_t Most>
struct ClientRows {
    std::array<RowValue, Most> values = {};
    size_t count = 0;

    size_t size() const { return count; }
    const RowValue &operator[](size_t row) const { return values[row]; }
    operator std::span<const RowValue>() const { return {values.data(), count}; }
};
using CwClientRows = ClientRows<kCwClientRows>;
using AudioClientRows = ClientRows<kAudioClientRows>;

PageSpec cw_client_page(bool usb_sound);
CwClientRows cw_client_rows(const CwValues &radio, const RemoteData &client);

PageSpec audio_client_page(bool usb_sound);
AudioClientRows audio_client_rows(const AudioValues &radio, const RemoteData &client);

}  // namespace ui
