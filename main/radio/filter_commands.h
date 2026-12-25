// The commands that set one value of the receive filter, and ask it back.
#pragma once

#include <array>

#include "filter_scale.h"

namespace radio {

using FilterMessage = std::array<char, 12>;

FilterMessage set_command(FilterCommand command, int value);
const char *question(FilterCommand command);

}  // namespace radio
