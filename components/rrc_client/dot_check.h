#pragma once

namespace rrc {

// With CONFIG_RRC_DOT_CHECK this compares dot() on the vector unit with dot_plain() and logs the cycles of both (tag
// RRC_DOT), which takes some 10 ms. Without it this does nothing (dot_check_off.cpp). Call it from the audio task, whose
// core and vector unit it is about.
void dot_check_run();

}  // namespace rrc
