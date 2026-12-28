// What cuts the display off from the radio. The one place for it: the main screen and the settings ask here.
#pragma once

#include <cstdint>

enum class LinkFault : uint8_t {
    None,
    NoArci,      // Nothing is heard from ARCI
    RemoteLost,  // The call to the radio unit is down. Only with the client of one, and it goes before NoArci
};

LinkFault link_fault();  // LVGL task only
