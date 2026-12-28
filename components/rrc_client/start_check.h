#pragma once

#include <cstdint>

#include "key_latch.h"

namespace rrc {

// The contacts of the check as bits: line_bit() of each KeyLine, and this one
inline constexpr uint8_t kPttContactBit = 1u << kKeyLines;

// The contacts behind the check
class StartPins {
public:
    // Those that are closed now
    virtual uint8_t closed() = 0;
    // The interrupt of each of these fires on its next edge
    virtual void arm(uint8_t contacts) = 0;

protected:
    ~StartPins() = default;
};

// Nothing may transmit until every contact has been open for kOpenUs without a break: a held contact, a mono plug
// in the wrong jack or a broken lead must not key a radio. It starts when the pull-ups are on. The straight key input
// counts too: a key that is down at start is as much a fault as a paddle. With a straight key in the KEY jack DASH is
// not asked, as its mono plug holds it closed.
//
// Once passed it stays passed. It asks for one wake-up at a time and none for a contact that is just held: the edge
// interrupts tell the rest. One task only.
class StartCheck {
public:
    static constexpr int64_t kSettleUs = 5'000;  // After the pull-ups, and after an edge before the next look
    static constexpr int64_t kOpenUs = 50'000;
    static constexpr int64_t kReportUs = 1'000'000;  // Not passed by then: it is told, once

    struct Result {
        int64_t wait_us = 0;  // Call wake() this long from now, or at an edge. 0: at an edge only
        uint8_t blocked = 0;  // Once: the contacts that hold the check back
    };

    explicit StartCheck(StartPins &pins) : pins_(pins) {}

    // At start, and again if the jack's setting changes before it passed
    Result start(int64_t now_us, bool straight_key);
    // For every wake-up. `edges` are the contacts whose interrupt fired, which is then off
    Result wake(int64_t now_us, uint8_t edges);

    bool started() const { return started_; }
    bool passed() const { return passed_; }

private:
    void settle(int64_t now_us);
    Result result(int64_t now_us);

    StartPins &pins_;
    int64_t settled_us_ = 0;
    int64_t open_since_us_ = 0;
    int64_t report_us_ = 0;
    uint8_t watched_ = 0;
    uint8_t disturbed_ = 0;  // Contacts that were closed or had an edge
    bool settling_ = false;
    bool open_ = false;  // Since open_since_us_, with every interrupt armed
    bool started_ = false;
    bool reported_ = false;
    bool passed_ = false;
};

}  // namespace rrc
