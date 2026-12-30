#include "settings/section_remote_levels.h"

#include <algorithm>
#include <cstdio>

namespace ui {
namespace {

constexpr const char *kOffOn[] = {"OFF", "ON"};
constexpr const char *kKeyJack[] = {"PADDLE", "REVERSE", "STRAIGHT"};  // In the order of KeyJack
constexpr const char *kListenSound[] = {"FILTERED", "WIDE"};            // In the order of ListenSound
constexpr const char *kListenView[] = {"3.4 kHz", "5 kHz"};             // In the order of ListenView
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
    {.label = "PC volume", .note = "How loud the PC hears the key", .type = RowType::Step,
     .range = remote_range(RemoteSetting::SidetoneToPc), .format = format_volume},
};

constexpr RowSpec kMicGain = {.label = "Mic gain", .note = "Microphone at this display", .type = RowType::Step,
                              .range = remote_range(RemoteSetting::MicGainDb), .format = format_gain};
constexpr RowSpec kSpeaker = {.label = "Speaker volume", .note = "Speaker of this display", .type = RowType::Step,
                              .range = remote_range(RemoteSetting::SpeakerVolume), .format = format_volume};
constexpr RowSpec kFullDuplex = {.label = "Full duplex", .note = "Hear on TX. RTP Tx mode: Continuous",
                                 .options = kOffOn, .first_is_off = true};
constexpr RowSpec kMuteDelay = {.label = "PTT-off mute delay", .note = "Speaker silent after transmit",
                                .type = RowType::Step, .range = remote_range(RemoteSetting::PttOffMuteMs),
                                .format = format_ms};

constexpr RowSpec kListenViewRow = {.label = "SSB view in LISTEN", .note = "How far the waterfall shows in SSB",
                                    .options = kListenView};
constexpr RowSpec kListenSpeaker = {.label = "Speaker in LISTEN", .note = "WIDE plays all of the radio's sound",
                                    .options = kListenSound};
constexpr RowSpec kListenUsb = {.label = "USB in LISTEN", .note = "WIDE suits FT8 and other digital modes",
                                .options = kListenSound};

const RowSpec &of_radio(CwRow row) { return cw_page().rows[static_cast<size_t>(row)]; }
const RowSpec &of_radio(AudioRow row) { return audio_page().rows[static_cast<size_t>(row)]; }

}  // namespace

PageSpec cw_client_page(bool usb_sound) {
    static const std::array<RowSpec, kCwClientRows> rows = [] {
        std::array<RowSpec, kCwClientRows> all = {kKeyerSpeedRow, kKeyJackRow, of_radio(CwRow::FilterFollows),
                                                  of_radio(CwRow::Sidetone), of_radio(CwRow::Pitch)};
        all[static_cast<size_t>(CwClientRow::Sidetone)].label = "Radio volume";  // Beside that of the display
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
    static const std::array<RowSpec, kAudioClientRows> rows = {
        kMicGain,
        of_radio(AudioRow::FmMicGain),
        of_radio(AudioRow::UsbInput),
        of_radio(AudioRow::Acc2Input),
        kFullDuplex,
        kMuteDelay,
        kSpeaker,
        of_radio(AudioRow::UsbOutput),
        of_radio(AudioRow::Acc2Output),
        kListenViewRow,
        kListenSpeaker,
        kListenUsb,
    };
    const size_t count = usb_sound ? kAudioClientRows : static_cast<size_t>(AudioClientRow::ListenUsb);
    return {std::span(rows).first(count), audio_page().headings, static_cast<size_t>(AudioClientRow::SpeakerVolume)};
}

std::array<RowValue, kAudioClientRows> audio_client_rows(const AudioValues &radio, const RemoteData &client) {
    const auto of_radio = audio_rows(radio);
    const auto radio_row = [&of_radio](AudioRow row) { return of_radio[static_cast<size_t>(row)]; };
    const bool duplex = client.value(RemoteSetting::FullDuplex) == 1;  // Then the speaker is never silenced
    return {{
        {.value = client.value(RemoteSetting::MicGainDb)},
        radio_row(AudioRow::FmMicGain),
        radio_row(AudioRow::UsbInput),
        radio_row(AudioRow::Acc2Input),
        {.value = client.value(RemoteSetting::FullDuplex)},
        {.value = client.value(RemoteSetting::PttOffMuteMs), .note = duplex ? "Not used with Full duplex" : nullptr,
         .dead = duplex},
        {.value = client.value(RemoteSetting::SpeakerVolume)},
        radio_row(AudioRow::UsbOutput),
        radio_row(AudioRow::Acc2Output),
        {.value = static_cast<int>(radio.listen_view)},
        {.value = static_cast<int>(radio.listen_speaker)},
        {.value = static_cast<int>(radio.listen_usb)},
    }};
}

}  // namespace ui
