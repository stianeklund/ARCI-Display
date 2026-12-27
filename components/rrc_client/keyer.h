#pragma once

#include <array>
#include <cstdint>
#include <memory>

#include "contact_debounce.h"
#include "key_latch.h"

namespace rrc {

// The contacts as read from the pins: true is closed
struct Contacts {
    bool dot = false;
    bool dash = false;
    bool straight = false;
    bool ptt = false;  // The keyer does not take it, see ContactInput
};

struct KeyerSettings {
    uint8_t speed_wpm = 20;  // 10 to 40
    uint16_t sidetone_hz = 700;
    uint8_t sidetone_db = 12;  // Attenuation, 0 is loudest
    bool paddle_reverse = false;
    // The radio unit plays each element this long after it happened, to even out the network. OpenRRC's default
    uint8_t key_delay_ms = 50;
};

// A key event as the radio unit takes it
using KeyEventWire = std::array<uint8_t, 8>;

// What the keyer does. Called from inside tick() and release()
class KeyerOutput {
public:
    virtual void tone_start(uint16_t hz, uint8_t db, uint16_t duration_ms) = 0;
    virtual void tone_release(uint16_t release_ms) = 0;
    virtual void key_event(bool down, uint32_t tick_ms, const KeyEventWire &wire) = 0;

protected:
    ~KeyerOutput() = default;
};

// OpenRRC's keyer as a control panel keyer: iambic mode B and a straight key. One task only.
class Keyer {
public:
    Keyer();
    ~Keyer();
    Keyer(const Keyer &) = delete;
    Keyer &operator=(const Keyer &) = delete;

    // False if there is no memory. `output` must live as long as the keyer.
    bool init(const KeyerSettings &settings, KeyerOutput &output);

    // One call for each millisecond while anything goes on. `now_ms` is the clock of the key events.
    void tick(const Contacts &contacts, uint32_t now_ms);

    uint32_t now_ms() const { return now_ms_; }

    // True while events from the radio unit hold the transmit audio back
    bool rx_hold() const;

    // Ends what is being keyed, at once, and ignores the contacts that are closed until they have opened
    void release();

    // The debounced contact: open() is false for one that was never seen open
    bool open(KeyLine line) const { return contact(line).open(); }
    bool settled(KeyLine line) const { return contact(line).settled(); }

    // True if further ticks with open contacts would change nothing but the clock
    bool at_rest() const;

private:
    struct State;  // OpenRRC's keyer, whose C header stays in the .cpp file

    const ContactDebounce &contact(KeyLine line) const { return contacts_[static_cast<size_t>(line)]; }
    ContactDebounce &contact(KeyLine line) { return contacts_[static_cast<size_t>(line)]; }

    std::unique_ptr<State> state_;
    KeyerOutput *output_ = nullptr;
    std::array<ContactDebounce, kKeyLines> contacts_;
    uint32_t now_ms_ = 0;
};

}  // namespace rrc
