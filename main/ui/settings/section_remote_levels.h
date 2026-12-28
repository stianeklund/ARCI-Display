// The rows that only a build with the client has on Settings > CW and > Audio levels: the keyer speed of the radio,
// which the display keys with too, and what the display itself plays and keys.
#pragma once

#include <array>

#include "settings/remote_data.h"
#include "settings/section_audio.h"
#include "settings/section_cw.h"

namespace ui {

// On the CW page, after the rows of CwRow
enum class CwClientRow : uint8_t { KeyerSpeed = 3, DisplaySidetone, SidetonePitch, KeyDelay, Paddle };
// On the audio page this one is first, and the rows of AudioRow follow it
inline constexpr int kSpeakerRow = 0;

std::span<const RowSpec> cw_client_specs();
std::array<RowValue, 8> cw_client_rows(const CwValues &radio, const RemoteData &client);

std::span<const RowSpec> audio_client_specs();
std::array<RowValue, 6> audio_client_rows(const AudioValues &radio, const RemoteData &client);

}  // namespace ui
