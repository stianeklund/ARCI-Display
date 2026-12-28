// What the radio and ARCI allow now. Settings that belong to the display itself do not ask this.
#pragma once

#include "settings/setting_row.h"

namespace ui {

struct RadioAccess {
    bool locked = false;  // The lock key of ARCI
    bool link = true;     // ARCI is heard
    bool power = true;
    bool transmitting = false;
    bool transmit_known = true;  // False: it could be transmitting now
    bool remote_lost = false;    // The call to the radio unit is down
};

// For what ARCI keeps for itself: the call to the radio unit does not matter to it
constexpr RadioAccess of_arci(RadioAccess radio) {
    radio.remote_lost = false;
    return radio;
}

Reason why_locked(const RadioAccess &radio);     // For what is stored in the radio, or with of_arci() in ARCI
Reason why_no_change(const RadioAccess &radio);  // As above, and only when it surely receives

// A level in the menu of the radio: it cannot even be read without the radio
RowValue level_row(int value, const RadioAccess &radio);

}  // namespace ui
