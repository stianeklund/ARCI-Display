#pragma once

#include <array>
#include <cstdint>

#include "key_latch.h"
#include "keyer.h"
#include "tick_schedule.h"

namespace rrc {

// The pins behind the runner
class KeyPins {
public:
    virtual Contacts read() = 0;
    // The interrupt of the line fires on its next edge again
    virtual void arm(KeyLine line) = 0;
    // It does not fire until armed again
    virtual void disarm(KeyLine line) = 0;

protected:
    ~KeyPins() = default;
};

// Decides when the keyer ticks. While somebody keys there is one tick for each millisecond. When the keyer is at
// rest there are none, and the next edge starts them again. One task only.
class KeyerRunner {
public:
    KeyerRunner(Keyer &keyer, KeyPins &pins) : keyer_(keyer), pins_(pins) {}

    // The first tick: arms the lines and sees which contacts are open. A contact that is closed now is ignored
    // until it has opened. Again after Keyer::configure() returned true: the lines the keyer now uses are armed, the
    // others disarmed.
    TickSchedule::Due start(int64_t now_us);

    // For every wake-up, by the timer or by an edge. `edges` are the lines that had one, now disarmed, and `closed`
    // those of them that read closed in the interrupt.
    // From rest the first tick runs at once, and the ticks after it are each 1 ms from `now_us`.
    TickSchedule::Due wake(int64_t now_us, uint8_t edges, uint8_t closed);

    // Of the lines that read closed: those of a contact that was open, so it has closed
    uint8_t closures(uint8_t closed) const;

    // True while the tick timer must run
    bool running() const { return running_; }

private:
    TickSchedule::Due run(int64_t now_us);
    void rearm();
    void hold_off_fresh();
    Contacts contacts();

    Keyer &keyer_;
    KeyPins &pins_;
    TickSchedule schedule_;
    uint8_t latched_ = 0;   // Closures the keyer has not seen yet
    uint8_t fresh_ = 0;     // Lines whose edge no tick has handled yet
    uint8_t disarmed_ = 0;  // Lines to arm again
    std::array<uint8_t, kKeyLines> arm_in_{};  // Ticks until then
    bool running_ = false;
};

}  // namespace rrc
