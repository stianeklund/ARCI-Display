#pragma once

#include "rrc_client_status.h"

namespace rrc {

// Who holds PTT: the contact and the display's CAT request (TX;), each counts by itself.
//
// block() is the release rule. It forgets the request: that takes a new TX;. A contact that is closed then must open
// once before it counts again. The contact starts blocked, so one that is closed at start-up does not key.
class PttGate {
public:
    // Each of these is true if state() changed
    bool set(bool closed) {
        const PttState before = state();
        closed_ = closed;
        if (!closed) {
            blocked_ = false;
        }
        return before != state();
    }

    bool request(bool on) {
        const PttState before = state();
        requested_ = on;
        return before != state();
    }

    bool block() {
        const PttState before = state();
        blocked_ = blocked_ || closed_;
        requested_ = false;
        return before != state();
    }

    PttState state() const { return {.contact = closed_ && !blocked_, .cat = requested_}; }
    bool active() const { return state().on(); }

private:
    bool closed_ = false;
    bool blocked_ = true;
    bool requested_ = false;
};

}  // namespace rrc
