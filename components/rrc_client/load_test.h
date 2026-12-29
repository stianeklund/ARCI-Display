#pragma once

namespace rrc {

// With CONFIG_RRC_LOAD_TEST a task of low priority on each core measures how much of the core the rest takes, and
// logs it (tag RRC_LOAD). Without it this does nothing (load_test_off.cpp). Call once.
void load_test_start();

}  // namespace rrc
