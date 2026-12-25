// The offset between the frequency on the screen and the one of the radio, while a transverter is in use.
#pragma once

#include <cstdint>
#include <optional>

namespace radio {

// What the messages said. An answer that is missing is empty
struct TransverterReport {
    bool arci_adds = false;              // UIXD1: ARCI converts in both directions, while menu 56 is on
    std::optional<bool> menu_on = {};    // EX056
    bool display_adds = false;           // The setting of this display. Only used when ARCI does not
    std::optional<uint64_t> xo_hz = {};  // XO
    bool xo_minus = false;
};

struct TransverterOffset {
    enum class Kind : uint8_t {
        None,
        ByArci,     // FA and FB carry the frequency on the screen
        ByDisplay,  // FA and FB carry the one of the radio
        Unknown,    // ARCI converts, but the display does not know by how much yet
    };
    Kind kind = Kind::None;
    bool minus = false;  // The screen shows less than the radio has
    uint64_t hz = 0;

    bool active() const { return kind != Kind::None; }
};

TransverterOffset transverter_offset(const TransverterReport &report);

// For FA and FB: the number to send so that the screen shows this frequency. Empty when the radio cannot go there.
// ARCI does not refuse those: it takes a number below the offset as one without offset, and moves others to 30 kHz
std::optional<uint32_t> number_to_send(uint32_t shown_hz, const TransverterOffset &offset);

}  // namespace radio
