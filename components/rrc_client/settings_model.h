#pragma once

#include <array>
#include <cstdint>
#include <string_view>

#include "keyer.h"
#include "rrc_client_settings.h"

namespace rrc {

struct StoredProfile {
    Profile profile;  // password_set is not kept here
    std::array<char, kPasswordMax + 1> password{};
};

struct SettingsData {
    CommonSettings common;
    std::array<StoredProfile, kProfiles> profiles{};
};

// What a board with nothing stored starts with: the options of the menu "OpenRRC client"
struct SettingsDefaults {
    std::string_view host{};  // These three are profile 1
    std::string_view user{};
    std::string_view password{};
    bool connect_at_start = false;
    int speaker_percent = 60;
    bool paddle_reverse = false;
    int mic_gain_db = 24;
    int tx_limit_s = 300;
};

// An option that lies between two steps goes to the nearest one, one out of range to the end of the range
SettingsData default_settings(const SettingsDefaults &defaults);

// False, and nothing changed, for a value the setting does not take
bool set_value(CommonSettings &settings, Setting setting, int value);

// Terminated, without control characters. A host has no spaces either, a user name no quotation mark
bool valid_profile(const Profile &profile);
bool valid_password(std::string_view password);

// The CW speed and pitch as the radio has them, for the keyer. Not stored
struct Cw {
    uint8_t speed_wpm;  // The keyer's 10 to 40
    uint16_t pitch_hz;
};

// What the radio tells: speed 4 to 60, pitch 300 to 1200, or 0 for one it has not told, which leaves what `cw` holds.
// False, and nothing changed, for any other value
bool take_radio_cw(Cw &cw, uint8_t speed_wpm, uint16_t pitch_hz);

// Speed of the radio, the sidetone at the set pitch or else at the radio's, and the rest as set
KeyerSettings keyer_settings(const CommonSettings &settings, const Cw &cw);

// The jitter buffer for this much sound, in packets of `packet_ms`: playing starts at `start`, and `size` leaves room
// for a third more
struct JitterPackets {
    uint8_t size;
    uint8_t start;
};
JitterPackets jitter_packets(uint8_t jitter_ms, uint8_t packet_ms);

}  // namespace rrc
