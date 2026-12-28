#include "settings/section_remote_levels.h"

#include <algorithm>
#include <cstdio>

namespace ui {
namespace {

constexpr const char *kKeyJack[] = {"PADDLE", "REVERSE", "STRAIGHT"};  // In the order of KeyJack
constexpr SliderRange kKeyerSpeed = {10, 40, 1};  // The keyer of the display does no more

void format_volume(int value, char *out, size_t size) {
    if (value == 0) std::snprintf(out, size, "Off");
    else std::snprintf(out, size, "%d", value);
}

void format_ms(int value, char *out, size_t size) { std::snprintf(out, size, "%d ms", value); }

void format_wpm(int value, char *out, size_t size) { std::snprintf(out, size, "%d WPM", value); }

// A straight key, or else the paddle's direction
int key_jack(const RemoteData &client) {
    if (client.value(RemoteSetting::StraightKey) == 1) return static_cast<int>(KeyJack::Straight);
    return client.value(RemoteSetting::PaddleReverse);  // Or not known
}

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
    {.label = "Sidetone to PC", .note = "How loud the PC hears the key", .type = RowType::Step,
     .range = remote_range(RemoteSetting::SidetoneToPc), .format = format_volume},
    {.label = "Key delay", .note = "Longer for an uneven network", .type = RowType::Step,
     .range = remote_range(RemoteSetting::KeyDelayMs), .format = format_ms},
    {.label = "KEY jack", .options = kKeyJack},
};

constexpr RowSpec kSpeaker = {.label = "Speaker volume", .note = "Speaker of the display", .type = RowType::Step,
                              .range = remote_range(RemoteSetting::SpeakerVolume), .format = format_volume};

}  // namespace

std::span<const RowSpec> cw_client_specs(bool usb_sound) {
    static const std::array<RowSpec, kCwClientRows> rows = [] {
        std::array<RowSpec, kCwClientRows> all = {};
        const auto next = std::ranges::copy(cw_specs(), all.begin()).out;
        std::ranges::copy(kCwRows, next);
        return all;
    }();
    static const std::array<RowSpec, kCwClientRows - 1> without_pc = [] {
        std::array<RowSpec, kCwClientRows - 1> some = {};
        for (size_t i = 0; i < some.size(); i++) {
            some[i] = rows[static_cast<size_t>(cw_client_row(static_cast<int>(i), false))];
        }
        return some;
    }();
    if (usb_sound) return rows;
    return without_pc;
}

CwClientRows cw_client_rows(const CwValues &radio, const RemoteData &client) {
    const auto of_radio = cw_rows(radio);
    const std::array<RowValue, kCwClientRows> all = {{
        of_radio[0],
        of_radio[1],
        of_radio[2],
        level_row(radio.speed_wpm, radio.radio),
        {.value = client.value(RemoteSetting::SidetoneVolume)},
        {.value = client.value(RemoteSetting::SidetonePitchHz)},
        {.value = client.value(RemoteSetting::SidetoneToPc)},
        {.value = client.value(RemoteSetting::KeyDelayMs)},
        {.value = key_jack(client)},
    }};
    CwClientRows rows;
    rows.count = cw_client_specs(client.usb_sound).size();
    for (size_t i = 0; i < rows.count; i++) {
        rows.values[i] = all[static_cast<size_t>(cw_client_row(static_cast<int>(i), client.usb_sound))];
    }
    return rows;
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
