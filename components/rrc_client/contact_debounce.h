#pragma once

#include <cstdint>

namespace rrc {

// One key contact, sampled once each millisecond. OpenRRC does not debounce (io/ext_io.c follows the pin).
// A change passes at once, so no edge is delayed. After it the contact is held for a few ms against bounce.
// As in OpenRRC, a contact that is closed from the start counts only after it has been open: a mono plug in the
// paddle jack must not key.
class ContactDebounce {
public:
    static constexpr uint8_t kHoldMs = 5;

    bool update(bool closed) {
        if (!seen_open_) {
            seen_open_ = !closed;
            return false;
        }
        if (hold_ > 0) {
            --hold_;
        }
        if (hold_ == 0 && closed != closed_) {
            closed_ = closed;
            hold_ = kHoldMs;
        }
        return closed_;
    }

    // A contact that is closed now counts again only after it has been open
    void require_open() {
        if (closed_) {
            seen_open_ = false;
            closed_ = false;
            hold_ = 0;
        }
    }

    bool open() const { return seen_open_ && !closed_; }
    bool closed() const { return closed_; }
    // The hold time is over: the next change passes at once
    bool settled() const { return hold_ == 0; }

private:
    bool seen_open_ = false;
    bool closed_ = false;
    uint8_t hold_ = 0;
};

}  // namespace rrc
