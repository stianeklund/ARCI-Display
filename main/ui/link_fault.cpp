#include "link_fault.h"

#include "radio_model.h"
#include "remote/remote_client.h"
#include "remote_built.h"

LinkFault link_fault() {
    if constexpr (kRemoteBuilt) {
        if (ui::remote_lost(remote_status())) return LinkFault::RemoteLost;
    }
    using State = radio::LinkMonitor::State;
    const State link = radio_model().link();
    return link == State::Unknown || link == State::Lost ? LinkFault::NoArci : LinkFault::None;
}
