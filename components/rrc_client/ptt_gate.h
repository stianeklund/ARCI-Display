#pragma once

namespace rrc {

// The PTT contact with the release rule: a contact that is closed when it is blocked must open once before it
// counts again. Starts blocked, so a contact closed at start-up does not key.
class PttGate {
public:
    // True if active() changed
    bool set(bool closed) {
        const bool before = active();
        closed_ = closed;
        if (!closed) {
            blocked_ = false;
        }
        return before != active();
    }

    void block() { blocked_ = blocked_ || closed_; }

    bool active() const { return closed_ && !blocked_; }

private:
    bool closed_ = false;
    bool blocked_ = true;
};

}  // namespace rrc
