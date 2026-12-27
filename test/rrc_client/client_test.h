// What the client tests share
#pragma once

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "client_rig.h"
#include "unity.h"

namespace rig {

inline bool contains(const std::string &text, const char *part) {
    return text.find(part) != std::string::npos;
}

inline unsigned count(const std::string &text, const char *part) {
    unsigned n = 0;
    for (size_t at = text.find(part); at != std::string::npos; at = text.find(part, at + 1)) {
        ++n;
    }
    return n;
}

// Without every occurrence of `part`. The radio unit polls its radio by itself (PS; and SM0;), and the radio's
// PS1; reaches the display through OpenRRC about once a second: both are in between everything else
inline std::string without(std::string text, const char *part) {
    const size_t length = std::char_traits<char>::length(part);
    for (size_t at = text.find(part); at != std::string::npos; at = text.find(part)) {
        text.erase(at, length);
    }
    return text;
}

inline std::string display_cat(Rig &rig) {
    return without(rig.take_cat(), "PS1;");
}

inline std::string radio_cat(Rig &rig) {
    return without(without(radio_unit_take_cat(rig.unit), "PS;"), "SM0;");
}

// The client's probes among the SIP messages it sent
inline unsigned probes(const std::string &sip) {
    return count(sip, "Call-ID: probe-");
}

// The BYEs that end a call: a probe is one too, with a Call-ID of its own
inline unsigned hang_ups(const std::string &sip) {
    return count(sip, "BYE sip:") - probes(sip);
}

// Keeps every datagram of one direction as text, and drops none
inline void sniff(sim::Channel &channel, uint16_t port, std::string &into) {
    channel.drop = [port, &into](const sim::Packet &packet) {
        if (packet.port == port) {
            into.append(packet.data.begin(), packet.data.end());
        }
        return false;
    };
}

inline bool reported(const Rig &rig, rrc::ClientState state, rrc::ClientReason reason) {
    for (const Status &status : rig.statuses) {
        if (status.state == state && status.reason == reason) {
            return true;
        }
    }
    return false;
}

// 20 ms pieces of a second of sound in which a sine of this amplitude is missing or too loud
inline unsigned broken_pieces(const std::vector<int16_t> &sound, int amplitude) {
    const size_t piece = sound.size() / 50;
    const double wanted = amplitude / std::sqrt(2.0);
    unsigned broken = 0;
    for (size_t at = 0; at + piece <= sound.size(); at += piece) {
        double sum = 0;
        for (size_t i = 0; i < piece; ++i) {
            sum += static_cast<double>(sound[at + i]) * sound[at + i];
        }
        const double rms = std::sqrt(sum / static_cast<double>(piece));
        broken += rms < wanted * 0.9 || rms > wanted * 1.1;
    }
    return broken;
}

}  // namespace rig

#define ASSERT_WITHIN_MS(rig, limit, condition) \
    TEST_ASSERT_TRUE_MESSAGE((rig).run_until([&] { return (condition); }, (limit)) >= 0, "not in time: " #condition)
