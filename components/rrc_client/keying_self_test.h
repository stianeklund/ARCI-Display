#pragma once

#include "engine.h"

namespace rrc {

// With CONFIG_RRC_KEYING_SELF_TEST a low priority task keys again and again and logs what the engine made of it.
// Without it this does nothing (keying_self_test_off.cpp).
void keying_self_test_start(const Engine &engine);

}  // namespace rrc
