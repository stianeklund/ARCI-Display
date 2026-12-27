#pragma once

#include "connection.h"
#include "engine.h"

namespace rrc {

// What the CW test looks at and drives
struct CwTestParts {
    Connection &connection;
    Engine &engine;
};

// With CONFIG_RRC_CW_TEST a task makes a call and, at each press of the BOOT button, sends one short sequence
// (cw_sequence.h) by closing the key contacts itself; a press while it sends stops it. It logs the call's state and
// what each sequence did (tag RRC_CW), and hangs up for good after the set minutes. Without it this does nothing
// (cw_test_off.cpp). Call once, after the engine has its connection; the parts must live for good.
void cw_test_start(const CwTestParts &parts);

}  // namespace rrc
