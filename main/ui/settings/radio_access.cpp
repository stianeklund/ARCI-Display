#include "settings/radio_access.h"

namespace ui {

Reason why_locked(const RadioAccess &radio) {
    return radio.locked ? Reason::Locked : radio.link ? Reason::None : Reason::LinkLost;
}

Reason why_no_change(const RadioAccess &radio) {
    const Reason locked = why_locked(radio);
    if (locked != Reason::None) return locked;
    return radio.transmitting ? Reason::OnAir : radio.transmit_known ? Reason::None : Reason::TransmitUnknown;
}

RowValue level_row(int value, const RadioAccess &radio) {
    const Reason locked = why_locked(radio);
    return {.value = value,
            .reason = locked == Reason::None && !radio.power ? Reason::RadioOff : locked,
            .dead = !radio.link || !radio.power};
}

}  // namespace ui
