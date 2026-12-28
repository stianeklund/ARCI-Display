#include "settings/section_remote_levels.h"

#include <algorithm>
#include <cstdio>

namespace ui {
namespace {

constexpr const char *kPaddle[] = {"NORMAL", "REVERSE"};
constexpr SliderRange kKeyerSpeed = {10, 40, 1};  // The keyer of the display does no more

void format_volume(int value, char *out, size_t size) {
    if (value == 0) std::snprintf(out, size, "Off");
    else std::snprintf(out, size, "%d", value);
}

void format_ms(int value, char *out, size_t size) { std::snprintf(out, size, "%d ms", value); }

void format_wpm(int value, char *out, size_t size) { std::snprintf(out, size, "%d WPM", value); }

void format_pitch(int value, char *out, size_t size) {
    if (value == kRemotePitchOfRadio) std::snprintf(out, size, "Radio");
    else std::snprintf(out, size, "%d Hz", value);
}

// In the order of CwClientRow
constexpr RowSpec kCwRows[] = {
    {.label = "Keyer speed", .note = "Speed of the radio and the display", .type = RowType::Step,
     .range = kKeyerSpeed, .format = format_wpm},
    {.label = "Display sidetone", .note = "Volume of the key on the display", .type = RowType::Step,
     .range = remote_range(RemoteSetting::SidetoneVolume), .format = format_volume},
    {.label = "Sidetone pitch", .note = "Tone of the key on the display", .type = RowType::Step,
     .range = remote_range(RemoteSetting::SidetonePitchHz), .format = format_pitch},
    {.label = "Key delay", .note = "Longer for an uneven network", .type = RowType::Step,
     .range = remote_range(RemoteSetting::KeyDelayMs), .format = format_ms},
    {.label = "Paddle", .options = kPaddle},
};

constexpr RowSpec kSpeaker = {.label = "Speaker volume", .note = "Speaker of the display", .type = RowType::Step,
                              .range = remote_range(RemoteSetting::SpeakerVolume), .format = format_volume};

}  // namespace

std::span<const RowSpec> cw_client_specs() {
    static const std::array<RowSpec, 8> rows = [] {
        std::array<RowSpec, 8> all = {};
        const auto next = std::ranges::copy(cw_specs(), all.begin()).out;
        std::ranges::copy(kCwRows, next);
        return all;
    }();
    return rows;
}

std::array<RowValue, 8> cw_client_rows(const CwValues &radio, const RemoteData &client) {
    const auto of_radio = cw_rows(radio);
    return {{
        of_radio[0],
        of_radio[1],
        of_radio[2],
        level_row(radio.speed_wpm, radio.radio),
        {.value = client.value(RemoteSetting::SidetoneVolume)},
        {.value = client.value(RemoteSetting::SidetonePitchHz)},
        {.value = client.value(RemoteSetting::KeyDelayMs)},
        {.value = client.value(RemoteSetting::PaddleReverse)},
    }};
}

std::span<const RowSpec> audio_client_specs() {
    static const std::array<RowSpec, 6> rows = [] {
        std::array<RowSpec, 6> all = {kSpeaker};
        std::ranges::copy(audio_specs(), all.begin() + 1);
        return all;
    }();
    return rows;
}

std::array<RowValue, 6> audio_client_rows(const AudioValues &radio, const RemoteData &client) {
    const auto of_radio = audio_rows(radio);
    return {{{.value = client.value(RemoteSetting::SpeakerVolume)}, of_radio[0], of_radio[1], of_radio[2], of_radio[3],
             of_radio[4]}};
}

}  // namespace ui
