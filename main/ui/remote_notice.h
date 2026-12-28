// The message of the main screen about the call to the radio unit: once when a fault begins or the client gives up, not
// again while it calls again for the same reason. A call that is up again, or none wanted, starts over.
#pragma once

#include "settings/remote_data.h"

namespace ui {

class RemoteNotice {
public:
    // The message to show for this status, or nullptr
    const char *take(const RemoteStatus &status) {
        const bool up = status.state == RemoteState::Connected && status.reason != RemoteReason::AudioLost;
        if (up || !status.wanted()) {
            told_ = RemoteReason::None;
            return nullptr;
        }
        const char *text = text_of(status.reason);
        if (text == nullptr || status.reason == told_) return nullptr;
        told_ = status.reason;
        return text;
    }

private:
    static constexpr const char *text_of(RemoteReason reason) {
        switch (reason) {
            case RemoteReason::NameNotFound: return "NAME NOT FOUND";
            case RemoteReason::NoAnswer: return "NO ANSWER";
            case RemoteReason::Rejected: return "REJECTED";
            case RemoteReason::WrongPassword: return "WRONG PASSWORD";
            case RemoteReason::HungUp: return "RADIO UNIT HUNG UP";
            case RemoteReason::NetworkDown: return "NO NETWORK";
            case RemoteReason::AudioLost: return "NOTHING HEARD";
            case RemoteReason::None:
            case RemoteReason::Stalled:
            case RemoteReason::TxLimit: break;
        }
        return nullptr;
    }

    RemoteReason told_ = RemoteReason::None;
};

}  // namespace ui
