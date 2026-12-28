// The rows that only a build with the client has on Settings > CW and > Audio levels: the keyer speed of the radio,
// which the display keys with too, and what the display itself plays and keys.
#pragma once

#include <array>

#include "settings/remote_data.h"
#include "settings/section_audio.h"
#include "settings/section_cw.h"

namespace ui {

// On the CW page, after the rows of CwRow
// SidetoneToPc is only there if the firmware has the USB sound card
enum class CwClientRow : uint8_t { KeyerSpeed = 3, DisplaySidetone, SidetonePitch, SidetoneToPc, KeyDelay, KeyJack };
inline constexpr size_t kCwClientRows = 9;  // At most
// The keys of "KEY jack", one row over PaddleReverse and StraightKey
enum class KeyJack : uint8_t { Paddle, Reverse, Straight };
// On the audio page this one is first, and the rows of AudioRow follow it
inline constexpr int kSpeakerRow = 0;

// The row that has this number on the screen
constexpr CwClientRow cw_client_row(int number, bool usb_sound) {
    const bool behind_gap = !usb_sound && number >= static_cast<int>(CwClientRow::SidetoneToPc);
    return static_cast<CwClientRow>(number + (behind_gap ? 1 : 0));
}

// The values of the rows that are there
struct CwClientRows {
    std::array<RowValue, kCwClientRows> values = {};
    size_t count = 0;

    size_t size() const { return count; }
    const RowValue &operator[](size_t row) const { return values[row]; }
    operator std::span<const RowValue>() const { return {values.data(), count}; }
};

std::span<const RowSpec> cw_client_specs(bool usb_sound);
CwClientRows cw_client_rows(const CwValues &radio, const RemoteData &client);

std::span<const RowSpec> audio_client_specs();
std::array<RowValue, 6> audio_client_rows(const AudioValues &radio, const RemoteData &client);

}  // namespace ui
