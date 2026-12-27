#pragma once

#include <cstdint>

// The state of the connection to the radio unit, for whoever shows it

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
    kUnsupportedAudio,  // The radio unit sends a coding that is not 8 kHz
};

struct ConnectionStatus {
    ClientState state = ClientState::kIdle;
    ClientReason reason = ClientReason::kNone;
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
    case ClientReason::kUnsupportedAudio:
        return "coding not 8 kHz";
    }
    return "?";
}

}  // namespace rrc
