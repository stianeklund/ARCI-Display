#pragma once

#include <cstdint>

// The state of the connection to the radio unit and of our PTT, for whoever shows them

namespace rrc {

enum class ClientState : uint8_t { kIdle, kResolving, kCalling, kInCall, kError };

enum class ClientReason : uint8_t {
    kNone,
    kNameNotResolved,
    kNoAnswer,
    kRejected,
    kWrongPassword,
    kRemoteHangup,
    kNetworkDown,
    kAudioLost,         // In a call: nothing heard from the radio unit, PTT released
    kStalled,           // The engine did not run for a while, PTT released
    kTxLimit,           // PTT was held for as long as it may be, and is released
};

// Who holds PTT: the contact, or the display with TX; over CAT
struct PttState {
    bool contact = false;
    bool cat = false;

    bool on() const { return contact || cat; }
    bool operator==(const PttState &) const = default;
};

struct ConnectionStatus {
    ClientState state = ClientState::kIdle;
    ClientReason reason = ClientReason::kNone;  // Of the state as it is now
    // The latest reason there was, kept until the next call comes up or a connection is asked for anew
    ClientReason last_error = ClientReason::kNone;
    // Of the sound the radio unit sends, which decides the coding of the call. 0: no call, or not yet known
    uint32_t coding_rate_hz = 0;

    bool operator==(const ConnectionStatus &) const = default;
};

constexpr const char *to_text(ClientState state) {
    switch (state) {
    case ClientState::kIdle:
        return "idle";
    case ClientState::kResolving:
        return "looking up the name";
    case ClientState::kCalling:
        return "calling";
    case ClientState::kInCall:
        return "in call";
    case ClientState::kError:
        return "error";
    }
    return "?";
}

constexpr const char *to_text(ClientReason reason) {
    switch (reason) {
    case ClientReason::kNone:
        return "none";
    case ClientReason::kNameNotResolved:
        return "name not found";
    case ClientReason::kNoAnswer:
        return "no answer";
    case ClientReason::kRejected:
        return "rejected";
    case ClientReason::kWrongPassword:
        return "wrong password";
    case ClientReason::kRemoteHangup:
        return "radio unit hung up";
    case ClientReason::kNetworkDown:
        return "network down";
    case ClientReason::kAudioLost:
        return "nothing heard";
    case ClientReason::kStalled:
        return "engine stalled";
    case ClientReason::kTxLimit:
        return "transmit time limit";
    }
    return "?";
}

constexpr const char *to_text(PttState ptt) {
    if (ptt.contact) {
        return ptt.cat ? "on, held by contact and CAT" : "on, held by the contact";
    }
    return ptt.cat ? "on, held by CAT" : "off";
}

}  // namespace rrc
