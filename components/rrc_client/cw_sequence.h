#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "key_latch.h"

namespace rrc {

// What happens to a contact, and when
struct CwContact {
    uint32_t ms = 0;
    KeyLine line = KeyLine::kDot;
    bool closed = false;
};

// The key goes down or up
struct CwEdge {
    uint32_t ms = 0;
    bool down = false;
};

// "VVV TEST" from the paddle, 2 s of rest, "TEST" from the straight key: what the contacts do so that the keyer in
// iambic mode B sends it, and what the key then does, both from the first element. A paddle is held through a run of
// equal elements and released in the middle of the last one; the other paddle closes in the gap before its element,
// where the keyer remembers it.
class CwSequence {
public:
    static constexpr uint32_t kPauseMs = 2000;

    explicit CwSequence(unsigned wpm);

    std::span<const CwContact> contacts() const { return {contacts_.data(), contact_count_}; }
    std::span<const CwEdge> key() const { return {key_.data(), key_count_}; }
    static constexpr size_t kMaxKeyEdges = 48;

private:
    static constexpr size_t kMaxContacts = 32;

    void add_contact(uint32_t ms, KeyLine line, bool closed);
    void add_element(uint32_t ms, uint32_t length_ms);

    std::array<CwContact, kMaxContacts> contacts_{};
    std::array<CwEdge, kMaxKeyEdges> key_{};
    size_t contact_count_ = 0;
    size_t key_count_ = 0;
};

struct CwTiming {
    bool in_order = true;  // No more edges than ideal, and down and up as there
    uint32_t largest_ms = 0;
};

// The edges that happened against the ideal ones, each from its first edge
CwTiming cw_timing(std::span<const CwEdge> ideal, std::span<const CwEdge> actual);

}  // namespace rrc
