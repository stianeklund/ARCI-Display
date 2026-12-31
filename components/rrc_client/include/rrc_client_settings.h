#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

// The stored settings of the client, for whoever shows and changes them

namespace rrc {

inline constexpr size_t kProfiles = 5;
inline constexpr size_t kProfileNameMax = 16;  // Bytes, as all the lengths here
inline constexpr size_t kHostMax = 32;
inline constexpr size_t kUserMax = 32;
inline constexpr size_t kPasswordMax = 10;

// The pitch of the display's sidetone in Hz: a fixed one, or the radio's CW pitch. "The radio's" is one step below the
// lowest fixed pitch, so that the setting is a range like the others and the minus key gets there from 300 Hz
inline constexpr uint16_t kSidetonePitchStepHz = 50;
inline constexpr uint16_t kSidetonePitchMinHz = 300;
inline constexpr uint16_t kSidetonePitchMaxHz = 1000;
inline constexpr uint16_t kSidetonePitchOfRadio = kSidetonePitchMinHz - kSidetonePitchStepHz;

// One radio unit. Without a host the profile is empty. Texts are zero terminated
struct Profile {
    std::array<char, kProfileNameMax + 1> name{};
    std::array<char, kHostMax + 1> host{};  // DNS name or dotted address
    std::array<char, kUserMax + 1> user{"1258"};
    uint16_t sip_port = 13000;  // Used here and at the radio unit
    uint16_t audio_port = 13001;
    uint16_t data_port = 13002;
    bool password_set = false;  // Told when read, ignored when written

    bool empty() const { return host.front() == '\0'; }
};

struct ProfileUpdate {
    Profile profile;
    const char *password = nullptr;  // nullptr: the stored one stays. "": none
};

// What holds for all profiles
struct CommonSettings {
    uint8_t selected_profile = 0;
    bool connect_at_start = false;
    uint8_t speaker_volume = 12;  // 0 (off) to 20, in steps of 2.5 dB
    uint8_t sidetone_volume = 12;
    uint8_t key_delay_ms = 50;  // The radio unit keys this long after the key here
    bool paddle_reverse = false;
    uint8_t mic_gain_db = 24;
    uint16_t tx_limit_s = 300;
    uint8_t jitter_ms = 60;  // Received sound that is buffered before it is played
    uint16_t sidetone_pitch_hz = kSidetonePitchOfRadio;  // Or a fixed one
    uint8_t sidetone_to_pc = 0;  // With the USB sound card: how loud the PC gets the sidetone, as sidetone_volume
    // What is in the KEY jack. A straight key is on DOT, and DASH, which its mono plug holds closed, is ignored
    bool straight_key = false;
    // The speaker stays on while we transmit. The radio unit sends sound then only with its "RTP Tx mode" set to
    // Continuous
    bool full_duplex = false;
    // The speaker stays muted this long after PTT. Without meaning with full duplex
    uint16_t ptt_off_mute_ms = 0;
    // With the USB sound card: the level of the radio's sound to the PC, in the steps of the speaker. 20 is as it comes
    uint8_t pc_volume = 20;

    bool operator==(const CommonSettings &) const = default;
};

// The common settings that are changed one at a time. The profile is selected with its own function. The order is that
// of the stored tags, so a new one goes at the end
enum class Setting : uint8_t {
    kConnectAtStart,
    kSpeakerVolume,
    kSidetoneVolume,
    kKeyDelayMs,
    kPaddleReverse,
    kMicGainDb,
    kTxLimitS,
    kJitterMs,
    kSidetonePitchHz,
    kSidetoneToPc,
    kStraightKey,
    kFullDuplex,
    kPttOffMuteMs,
    kPcVolume,
};
inline constexpr size_t kSettings = 14;

// The values a setting takes: min, min + step and so on up to max. Booleans are 0 and 1
struct SettingRange {
    uint16_t min;
    uint16_t max;
    uint16_t step;

    constexpr bool holds(int value) const { return value >= min && value <= max && (value - min) % step == 0; }
};

constexpr SettingRange setting_range(Setting setting) {
    switch (setting) {
    case Setting::kConnectAtStart:
    case Setting::kPaddleReverse:
    case Setting::kStraightKey:
    case Setting::kFullDuplex:
        return {0, 1, 1};
    case Setting::kSpeakerVolume:
    case Setting::kSidetoneVolume:
    case Setting::kSidetoneToPc:
    case Setting::kPcVolume:
        return {0, 20, 1};
    case Setting::kKeyDelayMs:
        return {0, 250, 10};
    case Setting::kMicGainDb:
        return {0, 42, 6};
    case Setting::kTxLimitS:
        return {30, 600, 30};
    case Setting::kJitterMs:
        return {40, 160, 20};
    case Setting::kSidetonePitchHz:
        return {kSidetonePitchOfRadio, kSidetonePitchMaxHz, kSidetonePitchStepHz};
    case Setting::kPttOffMuteMs:
        return {0, 500, 50};
    }
    return {0, 0, 1};
}

constexpr int setting_value(const CommonSettings &settings, Setting setting) {
    switch (setting) {
    case Setting::kConnectAtStart:
        return settings.connect_at_start;
    case Setting::kSpeakerVolume:
        return settings.speaker_volume;
    case Setting::kSidetoneVolume:
        return settings.sidetone_volume;
    case Setting::kKeyDelayMs:
        return settings.key_delay_ms;
    case Setting::kPaddleReverse:
        return settings.paddle_reverse;
    case Setting::kMicGainDb:
        return settings.mic_gain_db;
    case Setting::kTxLimitS:
        return settings.tx_limit_s;
    case Setting::kJitterMs:
        return settings.jitter_ms;
    case Setting::kSidetonePitchHz:
        return settings.sidetone_pitch_hz;
    case Setting::kSidetoneToPc:
        return settings.sidetone_to_pc;
    case Setting::kStraightKey:
        return settings.straight_key;
    case Setting::kFullDuplex:
        return settings.full_duplex;
    case Setting::kPttOffMuteMs:
        return settings.ptt_off_mute_ms;
    case Setting::kPcVolume:
        return settings.pc_volume;
    }
    return 0;
}

}  // namespace rrc
