#include "settings/section_remote_levels.h"

#include <algorithm>
#include <cstdio>

namespace ui {
namespace {

constexpr const char *kOffOn[] = {"OFF", "ON"};
constexpr const char *kKeyJack[] = {"PADDLE", "REVERSE", "STRAIGHT"};  // In the order of KeyJack
constexpr const char *kListenSound[] = {"FILTERED", "WIDE"};            // In the order of ListenSound
constexpr SliderRange kKeyerSpeed = {10, 40, 1};  // The keyer of the display does no more

void format_volume(int value, char *out, size_t size) {
    if (value == 0) std::snprintf(out, size, "Off");
    else std::snprintf(out, size, "%d", value);
}

void format_ms(int value, char *out, size_t size) { std::snprintf(out, size, "%d ms", value); }

void format_wpm(int value, char *out, size_t size) { std::snprintf(out, size, "%d WPM", value); }
void format_gain(int value, char *out, size_t size) { std::snprintf(out, size, "%d dB", value); }

// A straight key, or else the paddle's direction
int key_jack(const RemoteData &client) {
    if (client.value(RemoteSetting::StraightKey) == 1) return static_cast<int>(KeyJack::Straight);
    return client.value(RemoteSetting::PaddleReverse);  // Or not known
}

void format_pitch(int value, char *out, size_t size) {
    if (value == kRemotePitchOfRadio) std::snprintf(out, size, "Radio");
    else std::snprintf(out, size, "%d Hz", value);
}

constexpr const char *kOwnKey = "For the key at this display";

constexpr RowSpec kKeyerSpeedRow = {.label = "Keyer speed", .note = "Speed of the radio and the display",
                                    .type = RowType::Step, .range = kKeyerSpeed, .format = format_wpm};
constexpr RowSpec kKeyJackRow = {.label = "KEY jack", .options = kKeyJack};
// After the radio's rows, in the order of CwClientRow
constexpr RowSpec kDisplayKeyRows[] = {
    {.label = "Display volume", .note = kOwnKey, .type = RowType::Step,
     .range = remote_range(RemoteSetting::SidetoneVolume), .format = format_volume},
    {.label = "Display pitch", .note = kOwnKey, .type = RowType::Step,
     .range = remote_range(RemoteSetting::SidetonePitchHz), .format = format_pitch},
    {.label = "PC USB sidetone", .note = "Level of the CW sidetone to the PC", .type = RowType::Step,
     .range = remote_range(RemoteSetting::SidetoneToPc), .format = format_volume},
};

constexpr RowSpec kMicGain = {.label = "Mic gain", .note = "Microphone at this display", .type = RowType::Step,
                              .range = remote_range(RemoteSetting::MicGainDb), .format = format_gain};
constexpr RowSpec kSpeaker = {.label = "Speaker volume", .note = "Speaker of this display", .type = RowType::Step,
                              .range = remote_range(RemoteSetting::SpeakerVolume), .format = format_volume};
constexpr RowSpec kPcUsbVolume = {.label = "PC USB volume", .note = "Radio's sound, from this display to the PC",
                                  .type = RowType::Step, .range = remote_range(RemoteSetting::PcVolume),
                                  .format = format_volume};
constexpr RowSpec kFullDuplex = {.label = "Full duplex", .note = "Hear on TX. RTP Tx mode: Continuous",
                                 .options = kOffOn, .first_is_off = true};
constexpr RowSpec kMuteDelay = {.label = "PTT-off mute delay", .note = "Speaker silent after transmit",
                                .type = RowType::Step, .range = remote_range(RemoteSetting::PttOffMuteMs),
                                .format = format_ms};

constexpr RowSpec kListenSpeaker = {.label = "Speaker in LISTEN", .note = "WIDE plays all of the radio's sound",
                                    .options = kListenSound};
constexpr RowSpec kListenPcUsb = {.label = "PC USB in LISTEN", .note = "WIDE suits FT8 and other digital modes",
                                .options = kListenSound};

const RowSpec &of_radio(CwRow row) { return cw_page().rows[static_cast<size_t>(row)]; }
const RowSpec &of_radio(AudioRow row) { return audio_page().rows[static_cast<size_t>(row)]; }

// Of what is in the order of AudioClientRow, what a page has, by place
template <typename T>
std::array<T, kAudioClientRows> placed(const std::array<T, kAudioClientRows> &all, const AudioClientList &list) {
    std::array<T, kAudioClientRows> on_page = {};
    for (size_t i = 0; i < list.count; i++) on_page[i] = all[static_cast<size_t>(list.rows[i])];
    return on_page;
}

}  // namespace

PageSpec cw_client_page(bool usb_sound) {
    static const std::array<RowSpec, kCwClientRows> rows = [] {
        std::array<RowSpec, kCwClientRows> all = {kKeyerSpeedRow, kKeyJackRow, of_radio(CwRow::FilterFollows),
                                                  of_radio(CwRow::Sidetone), of_radio(CwRow::Pitch)};
        // Beside those of the display
        all[static_cast<size_t>(CwClientRow::Sidetone)].label = "Radio volume";
        all[static_cast<size_t>(CwClientRow::Pitch)].label = "Radio CW pitch";
        std::ranges::copy(kDisplayKeyRows, all.begin() + static_cast<size_t>(CwClientRow::DisplaySidetone));
        return all;
    }();
    const size_t count = usb_sound ? kCwClientRows : static_cast<size_t>(CwClientRow::SidetoneToPc);
    return {std::span(rows).first(count), cw_page().headings, static_cast<size_t>(CwClientRow::Sidetone)};
}

CwClientRows cw_client_rows(const CwValues &radio, const RemoteData &client) {
    const auto of_radio = cw_rows(radio);
    const auto radio_row = [&of_radio](CwRow row) { return of_radio[static_cast<size_t>(row)]; };
    CwClientRows rows;
    rows.values = {{
        level_row(radio.speed_wpm, radio.radio),
        {.value = key_jack(client)},
        radio_row(CwRow::FilterFollows),
        radio_row(CwRow::Sidetone),
        radio_row(CwRow::Pitch),
        {.value = client.value(RemoteSetting::SidetoneVolume)},
        {.value = client.value(RemoteSetting::SidetonePitchHz)},
        {.value = client.value(RemoteSetting::SidetoneToPc)},
    }};
    rows.count = cw_client_page(client.usb_sound).rows.size();
    return rows;
}

PageSpec audio_client_page(bool usb_sound) {
    static const std::array<RowSpec, kAudioClientRows> all = {
        kSpeaker,
        kPcUsbVolume,
        kMicGain,
        kListenSpeaker,
        kListenPcUsb,
        kFullDuplex,
        kMuteDelay,
        of_radio(AudioRow::FmMicGain),
        of_radio(AudioRow::UsbOutput),
        of_radio(AudioRow::UsbInput),
        of_radio(AudioRow::Acc2Output),
        of_radio(AudioRow::Acc2Input),
    };
    static const auto with_usb = placed(all, audio_client_list(true));
    static const auto without_usb = placed(all, audio_client_list(false));
    const AudioClientList list = audio_client_list(usb_sound);
    return {std::span(usb_sound ? with_usb : without_usb).first(list.count), {"THIS DISPLAY", "RADIO"},
            list.place(AudioClientRow::FmMicGain)};
}

AudioClientRows audio_client_rows(const AudioValues &radio, const RemoteData &client) {
    const auto of_radio = audio_rows(radio);
    const auto radio_row = [&of_radio](AudioRow row) { return of_radio[static_cast<size_t>(row)]; };
    const bool duplex = client.value(RemoteSetting::FullDuplex) == 1;  // Then the speaker is never silenced
    const std::array<RowValue, kAudioClientRows> all = {{
        {.value = client.value(RemoteSetting::SpeakerVolume)},
        {.value = client.value(RemoteSetting::PcVolume)},
        {.value = client.value(RemoteSetting::MicGainDb)},
        {.value = static_cast<int>(radio.listen_speaker)},
        {.value = static_cast<int>(radio.listen_usb)},
        {.value = client.value(RemoteSetting::FullDuplex)},
        {.value = client.value(RemoteSetting::PttOffMuteMs), .note = duplex ? "Not used with Full duplex" : nullptr,
         .dead = duplex},
        radio_row(AudioRow::FmMicGain),
        radio_row(AudioRow::UsbOutput),
        radio_row(AudioRow::UsbInput),
        radio_row(AudioRow::Acc2Output),
        radio_row(AudioRow::Acc2Input),
    }};
    const AudioClientList list = audio_client_list(client.usb_sound);
    return {.values = placed(all, list), .count = list.count};
}

}  // namespace ui
