#pragma once

#include "connection.h"
#include "level_meter.h"

namespace rrc {

// What the transmit test looks at
struct TransmitTestParts {
    Connection &connection;
    const LevelMeter &microphone;
};

// With CONFIG_RRC_TRANSMIT_TEST a low priority task makes a call, logs each second what is heard by the microphone,
// who holds PTT and what goes over the network (tag RRC_TX), and hangs up for good after the set minutes. It never
// keys: that is for the PTT contact. Without it this does nothing (transmit_test_off.cpp). Call once; the parts must
// live for good.
void transmit_test_start(const TransmitTestParts &parts);

}  // namespace rrc
