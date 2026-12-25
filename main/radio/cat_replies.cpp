#include "cat_replies.h"

#include "radio_menu.h"

namespace radio {

namespace {

constexpr size_t kPlaceListLength = kKeyPlaceCount * 3 - 1;  // "01,02,..."
constexpr size_t kMenuValueMax = 8;                          // Characters

bool is_digit(char c) {
    return c >= '0' && c <= '9';
}

bool take_prefix(std::string_view &text, std::string_view prefix) {
    if (!text.starts_with(prefix)) return false;
    text.remove_prefix(prefix.size());
    return true;
}

// Two digits up to max
std::optional<uint8_t> take_two_digits(std::string_view &text, int max) {
    if (text.size() < 2 || !is_digit(text[0]) || !is_digit(text[1])) return std::nullopt;
    const int value = (text[0] - '0') * 10 + (text[1] - '0');
    if (value > max) return std::nullopt;
    text.remove_prefix(2);
    return static_cast<uint8_t>(value);
}

template <size_t N>
bool copy(std::string_view text, char (&out)[N]) {
    if (text.size() >= N) return false;
    out[text.copy(out, N - 1)] = '\0';
    return true;
}

// "07,20M FT8,FA00014074000|MD2"
MacroReply parse_macro(std::string_view text) {
    MacroReply reply;
    const std::optional<uint8_t> id = take_two_digits(text, kMacroCount);
    if (!id || *id == 0 || !take_prefix(text, ",")) return {};
    const size_t comma = text.find(',');
    if (comma == std::string_view::npos) return {};
    if (!copy(text.substr(0, comma), reply.macro.name)) return {};
    if (!copy(text.substr(comma + 1), reply.macro.command)) return {};
    reply.macro.id = *id;
    reply.kind = MacroReplyKind::Macro;
    return reply;
}

// "07"
MacroReply parse_deleted(std::string_view text) {
    MacroReply reply;
    const std::optional<uint8_t> id = take_two_digits(text, kMacroCount);
    if (!id || *id == 0 || !text.empty()) return {};
    reply.macro.id = *id;
    reply.kind = MacroReplyKind::Deleted;
    return reply;
}

// "01,02,03,00,05,00,07,08,00,10,11,50"
MacroReply parse_all_places(std::string_view text) {
    MacroReply reply;
    for (size_t i = 0; i < reply.places.size(); ++i) {
        if (i > 0 && !take_prefix(text, ",")) return {};
        const std::optional<uint8_t> id = take_two_digits(text, kMacroCount);
        if (!id) return {};
        reply.places[i] = *id;
    }
    reply.kind = MacroReplyKind::AllPlaces;
    return reply;
}

// "7,05" or "10,05"
MacroReply parse_one_place(std::string_view text) {
    MacroReply reply;
    if (text.size() == 4 && is_digit(text[0])) {
        reply.place = text[0] - '0';
        text.remove_prefix(1);
        if (reply.place == 0) return {};
    } else if (const std::optional<uint8_t> place = take_two_digits(text, kKeyPlaceCount); place && *place >= 10) {
        reply.place = *place;
    } else {
        return {};
    }
    if (!take_prefix(text, ",")) return {};
    const std::optional<uint8_t> id = take_two_digits(text, kMacroCount);
    if (!id || !text.empty()) return {};
    reply.macro.id = *id;
    reply.kind = MacroReplyKind::OnePlace;
    return reply;
}

// False when there is something behind the ';'
bool take_end(std::string_view &text) {
    const size_t end = text.find(';');
    if (end == std::string_view::npos) return true;
    if (end + 1 != text.size()) return false;
    text.remove_suffix(1);
    return true;
}

// Only digits, and not too many for an int
std::optional<int> parse_number(std::string_view text) {
    if (text.empty() || text.size() > kMenuValueMax) return std::nullopt;
    int value = 0;
    for (const char c : text) {
        if (!is_digit(c)) return std::nullopt;
        value = value * 10 + (c - '0');
    }
    return value;
}

std::optional<bool> parse_switch(std::string_view text, std::string_view command) {
    if (!take_end(text) || !take_prefix(text, command)) return std::nullopt;
    if (text == "0") return false;
    if (text == "1") return true;
    return std::nullopt;
}

}  // namespace

MacroReply parse_macro_reply(std::string_view text, size_t longest) {
    if (text.size() >= longest && !text.ends_with(';')) return {};
    if (!take_end(text)) return {};
    // The answer to an own MXW has no texts and is not valid: nothing to take over
    if (take_prefix(text, "MXR") || take_prefix(text, "MXW")) return parse_macro(text);
    if (take_prefix(text, "MXD")) return parse_deleted(text);
    if (!take_prefix(text, "MXA")) return {};
    return text.size() == kPlaceListLength ? parse_all_places(text) : parse_one_place(text);
}

std::optional<RadioMenuAnswer> parse_radio_menu(std::string_view text) {
    if (!take_end(text) || !take_prefix(text, "EX")) return std::nullopt;
    const std::optional<int> number = parse_number(text.substr(0, 3));
    if (!number || text.size() < 3) return std::nullopt;
    text.remove_prefix(3);
    if (!take_prefix(text, "0000")) return std::nullopt;
    const std::optional<int> position = parse_number(text);
    if (!position) return std::nullopt;

    for (const RadioMenu &menu : {kSidetoneMenu, kCwPitchMenu, kFmMicGainMenu, kUsbInputMenu, kUsbOutputMenu,
                                  kAcc2InputMenu, kAcc2OutputMenu}) {
        if (menu.number != *number) continue;
        if (*position > menu.last_position()) return std::nullopt;
        return RadioMenuAnswer{menu.number, menu.value_at(*position)};
    }
    return std::nullopt;
}

std::optional<bool> parse_lock(std::string_view text) {
    if (!take_end(text) || !text.ends_with('0')) return std::nullopt;
    text.remove_suffix(1);  // P2, always 0
    return parse_switch(text, "LK");
}

std::optional<bool> parse_fine_step(std::string_view text) { return parse_switch(text, "FS"); }

std::optional<bool> parse_transverter_enabled(std::string_view text) { return parse_switch(text, "UIXD"); }

std::optional<bool> parse_filter_follows_vfo(std::string_view text) { return parse_switch(text, "UIFF"); }

std::optional<bool> parse_updates_from_arci(std::string_view text) { return parse_switch(text, "UIDE"); }

}  // namespace radio
