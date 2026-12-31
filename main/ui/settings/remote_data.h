// What the settings pages show of the client of a radio unit, and what they change. No types of the client itself,
// so the screens also build without it.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "widgets/slider.h"

namespace ui {

inline constexpr int kRemoteProfiles = 5;
inline constexpr size_t kRemoteNameMax = 16;  // Bytes, as all the lengths here
inline constexpr size_t kRemoteHostMax = 32;
inline constexpr size_t kRemoteUserMax = 32;
inline constexpr size_t kRemotePasswordMax = 10;

// In the order of the client
enum class RemoteState : uint8_t { Off, Resolving, Calling, Connected, Error };
enum class RemoteReason : uint8_t {
    None,
    NameNotFound,
    NoAnswer,
    Rejected,
    WrongPassword,
    HungUp,
    NetworkDown,
    AudioLost,
    Stalled,
    TxLimit,
};

struct RemoteStatus {
    RemoteState state = RemoteState::Off;
    RemoteReason reason = RemoteReason::None;      // Of the state as it is now
    RemoteReason last_error = RemoteReason::None;  // Kept until the next call is up
    uint32_t coding_rate_hz = 0;                   // 0: not known

    // A connection is up or being made
    bool wanted() const { return state != RemoteState::Off; }

    bool operator==(const RemoteStatus &) const = default;
};

// The client calls no more after a wrong password, but it takes no changes until it is told to disconnect
constexpr bool must_disconnect(const RemoteStatus &status) {
    return status.state == RemoteState::Error && status.reason == RemoteReason::WrongPassword;
}

// The call to the radio unit is wanted but down. Not while it is made for the first time
constexpr bool remote_lost(const RemoteStatus &status) {
    switch (status.state) {
        case RemoteState::Off: break;  // Also after a wrong password: the client was told to disconnect
        case RemoteState::Resolving:
        case RemoteState::Calling: return status.last_error != RemoteReason::None;
        case RemoteState::Connected: return status.reason == RemoteReason::AudioLost;
        case RemoteState::Error: return true;
    }
    return false;
}

// One radio unit. Without a host there is none
struct RemoteProfile {
    char name[kRemoteNameMax + 1] = {};
    char host[kRemoteHostMax + 1] = {};
    char user[kRemoteUserMax + 1] = {};
    bool password_set = false;  // The password itself cannot be read
};

// The settings that are changed one at a time, in the order of the client. Switches are 0 and 1
enum class RemoteSetting : uint8_t {
    ConnectAtStart,
    SpeakerVolume,
    SidetoneVolume,
    KeyDelayMs,
    PaddleReverse,
    MicGainDb,
    TxLimitS,
    JitterMs,
    SidetonePitchHz,
    SidetoneToPc,
    StraightKey,
    FullDuplex,
    PttOffMuteMs,
    PcVolume,
};
inline constexpr size_t kRemoteSettings = 14;
// Of SidetonePitchHz: the display's sidetone follows the radio's CW pitch. One step below the lowest fixed pitch
inline constexpr int kRemotePitchOfRadio = 250;

// What the pages offer. The client may accept more
constexpr SliderRange remote_range(RemoteSetting setting) {
    switch (setting) {
        case RemoteSetting::ConnectAtStart:
        case RemoteSetting::PaddleReverse:
        case RemoteSetting::StraightKey:
        case RemoteSetting::FullDuplex: return {0, 1, 1};
        case RemoteSetting::SpeakerVolume:
        case RemoteSetting::SidetoneVolume:
        case RemoteSetting::SidetoneToPc:
        case RemoteSetting::PcVolume: return {0, 20, 1};
        case RemoteSetting::KeyDelayMs: return {0, 250, 10};
        case RemoteSetting::MicGainDb: return {0, 42, 6};
        case RemoteSetting::TxLimitS: return {60, 600, 60};
        case RemoteSetting::JitterMs: return {40, 160, 20};
        case RemoteSetting::SidetonePitchHz: return {kRemotePitchOfRadio, 1000, 50};
        case RemoteSetting::PttOffMuteMs: return {0, 500, 50};
    }
    return {0, 0, 1};
}

struct RemoteData {
    RemoteStatus status;
    // Of the radio's sound in the last minute, in tenths of a percent. Nothing: not known
    std::optional<uint16_t> audio_loss;
    std::array<RemoteProfile, kRemoteProfiles> profiles;
    int selected = 0;
    bool usb_sound = false;  // The firmware is the PC's sound card too
    // -1: not known
    std::array<int, kRemoteSettings> settings = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1};

    int value(RemoteSetting setting) const { return settings[static_cast<size_t>(setting)]; }
    int &value(RemoteSetting setting) { return settings[static_cast<size_t>(setting)]; }
};

}  // namespace ui
