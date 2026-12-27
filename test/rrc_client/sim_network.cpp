#include "sim_network.h"

namespace sim {

unsigned Channel::chance() {
    random_ ^= random_ << 13;
    random_ ^= random_ >> 17;
    random_ ^= random_ << 5;
    return random_ % 1000;
}

void Channel::send(uint32_t now_ms, uint16_t source_port, uint16_t port, std::span<const uint8_t> data) {
    ++sent;
    ++sent_to[port];
    Packet packet{source_port, port, {data.begin(), data.end()}};
    if (link.cut || (drop && drop(packet)) || (link.loss_permille != 0 && chance() < link.loss_permille)) {
        return;
    }
    const int copies = link.duplicate_permille != 0 && chance() < link.duplicate_permille ? 2 : 1;
    for (int i = 0; i < copies; ++i) {
        uint32_t due = now_ms + link.delay_ms;
        if (link.jitter_ms != 0) {
            due += chance() % (link.jitter_ms + 1);
        }
        if (link.reorder_permille != 0 && chance() < link.reorder_permille) {
            due += 30;
        }
        flying_.emplace(std::pair{due, order_++}, packet);
    }
}

void Channel::deliver(uint32_t now_ms, const std::function<void(const Packet &)> &receive) {
    while (!flying_.empty() && flying_.begin()->first.first <= now_ms) {
        const Packet packet = std::move(flying_.begin()->second);
        flying_.erase(flying_.begin());
        if (!link.cut) {
            receive(packet);
        }
    }
}

}  // namespace sim
