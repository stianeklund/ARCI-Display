// What the client tests share
#pragma once

#include <cstdio>
#include <string>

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

}  // namespace rig

#define ASSERT_WITHIN_MS(rig, limit, condition) \
    TEST_ASSERT_TRUE_MESSAGE((rig).run_until([&] { return (condition); }, (limit)) >= 0, "not in time: " #condition)
