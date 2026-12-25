// Reads the answers of ARCI and the radio that need more than a number. The final ';' may be missing:
// uart.cpp takes it off.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

#include "macro_store.h"

namespace radio {

enum class MacroReplyKind : uint8_t {
    NotValid,   // All other fields are empty
    Macro,      // MXR, or MXW with texts (a change made on the PC): macro. Its texts are empty when ARCI has none
    Deleted,    // MXD: macro.id. ARCI also took it off its keys
    AllPlaces,  // MXA with a list: places
    OnePlace,   // MXA after a change of one key: place, and macro.id (0: no macro)
};

struct MacroReply {
    MacroReplyKind kind = MacroReplyKind::NotValid;
    int place = 0;  // 1-12
    Macro macro;
    KeyPlaces places = {};
};

// longest is what the receive buffer can hold: a text of that length without its ';' may
// have lost its end, and is not valid
MacroReply parse_macro_reply(std::string_view text, size_t longest);

struct RadioMenuAnswer {
    int number = 0;
    int value = 0;  // As the menu of the radio shows it
};

// EX, only for the menus of radio_menu.h
std::optional<RadioMenuAnswer> parse_radio_menu(std::string_view text);

// True for on. No value for a question, and for a damaged answer
std::optional<bool> parse_lock(std::string_view text);                // LK, the panel lock
std::optional<bool> parse_fine_step(std::string_view text);           // FS, fine tuning
std::optional<bool> parse_transverter_enabled(std::string_view text); // UIXD, ARCI adds the transverter offset
std::optional<bool> parse_filter_follows_vfo(std::string_view text);  // UIFF, filter A or B with the VFO in CW split
std::optional<bool> parse_updates_from_arci(std::string_view text);   // UIDE, off: ARCI only answers UIDE;

}  // namespace radio
