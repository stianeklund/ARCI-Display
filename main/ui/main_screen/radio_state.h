// What every part of the main screen needs to know about the radio.
#pragma once

#include <cstdint>

namespace ui {

enum class RadioState : uint8_t { Off, NoLink, Receive, Transmit };

}  // namespace ui
