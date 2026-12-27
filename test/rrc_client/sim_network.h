#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <span>
#include <utility>
#include <vector>

namespace sim {

struct Packet {
    uint16_t source_port = 0;
    uint16_t port = 0;
    std::vector<uint8_t> data;
};

// What a direction of the link does to its datagrams
struct Link {
    uint32_t delay_ms = 2;
    uint32_t jitter_ms = 0;       // Added evenly from 0 to this, so datagrams overtake each other
    unsigned loss_permille = 0;
    unsigned duplicate_permille = 0;
    unsigned reorder_permille = 0;  // These come 30 ms later
    bool cut = false;
};

// One direction of an in-memory network. The same seed gives the same run.
class Channel {
public:
    explicit Channel(uint32_t seed) : random_(seed) {}

    void send(uint32_t now_ms, uint16_t source_port, uint16_t port, std::span<const uint8_t> data);
    // Calls `receive` for each datagram that has arrived by now
    void deliver(uint32_t now_ms, const std::function<void(const Packet &)> &receive);

    Link link;
    // True drops the datagram
    std::function<bool(const Packet &)> drop;

    size_t sent = 0;
    std::map<uint16_t, size_t> sent_to;  // By port

private:
    unsigned chance();  // 0..999

    std::multimap<std::pair<uint32_t, uint64_t>, Packet> flying_;
    uint64_t order_ = 0;
    uint32_t random_;
};

}  // namespace sim
