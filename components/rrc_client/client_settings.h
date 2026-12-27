#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace rrc {

// Text fields are zero terminated. The lengths are the ones the radio unit can hold
struct ClientSettings {
    static constexpr size_t kPasswordMax = 10;

    std::array<char, 33> host{};         // Radio unit: DNS name or dotted address
    std::array<char, 33> user{"1258"};   // Digest user name
    std::array<char, 33> caller_user{};  // From user, may stay empty
    std::array<char, kPasswordMax + 1> password{};

    uint16_t sip_port = 13000;  // OpenRRC's ports, used here and at the radio unit
    uint16_t audio_port = 13001;
    uint16_t data_port = 13002;  // "CMD port": radio control
    std::array<uint8_t, 6> mac{};

    uint8_t packet_ms = 20;
    uint8_t jitter_size = 4;  // Packets
    uint8_t jitter_start = 3;
    bool conceal = false;  // Noise in place of a lost packet
    bool adaptive_delay = false;

    uint32_t cat_baud = 115200;  // Of the display link

    // False: receive only. Contacts and keyer are not passed on, the microphone is silent and CatGuard takes out the
    // CAT commands that transmit, so nothing here can key the radio
    bool transmit = false;
    // PTT that has been on for this long without a break is released. Keying is not PTT and not limited by it
    uint16_t tx_limit_s = 300;
    // False: the radio unit's sound stays on while we transmit, to hear the radio's transmit monitor. The radio unit
    // sends it only with its "RTP Tx mode" set to Continuous
    bool mute_on_transmit = true;
};

}  // namespace rrc
