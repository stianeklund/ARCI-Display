// What a tap on an option of a strip does, and what must be known of the radio for it.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>

#include "touch_policy.h"
#include "transverter_offset.h"
#include "vfo_view.h"

namespace radio {

inline constexpr int kExtraOption = 13;  // The number of the option that stands apart, as in ui::StripData

struct ChoiceState {
    TouchState touch = {};
    VfoState vfo = {};
    int agc = -1;  // P1 of GC
    TransverterOffset offset = {};
    uint32_t last_60m_hz = 0;  // Where the receive frequency was last in that band, 0: nowhere yet
};

struct Pick {
    // Open: the keys to type a frequency. Nothing: see message
    TouchResult::Kind kind = TouchResult::Kind::Nothing;
    std::array<char, 64> commands = {};  // One message for uart_write_message(). Empty unless kind is Send
    const char *message = "";            // For the message line, also when the strip closes
    bool closes = false;                 // The strip, and with it the level that ARCI has open
    // To show at once. The questions at the end of commands can correct them, but ARCI often answers with the value it was
    // just given: one that the radio did not take then stays until ARCI hears otherwise
    RadioValues values = {};
    int cat_mode = 0;
    int agc = -1;
};

Pick no_change(const ChoiceState &state);
Pick send_commands(const ChoiceState &state, std::string_view commands);
Pick refuse(const ChoiceState &state, const char *message);
void add_commands(Pick &pick, std::string_view commands);

// Locked, on the air or without a link. Empty: this key may do its work
std::optional<Pick> refused(Touch key, const ChoiceState &state);

}  // namespace radio
