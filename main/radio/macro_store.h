// The macros of ARCI and the keys they are on, as far as ARCI has told us. ARCI keeps and runs them.
#pragma once

#include <array>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace radio {

inline constexpr int kMacroCount = 50;
inline constexpr int kKeyPlaceCount = 12;  // 1-6: F1 to F6 pressed, 7-12: F1 to F6 held
inline constexpr size_t kMacroNameMax = 31;
inline constexpr size_t kMacroCommandMax = 63;
inline constexpr size_t kMacroMessageMax = 61;  // uart_write_message() refuses longer ones
inline constexpr size_t kMacroTextsMax = kMacroMessageMax - std::string_view("MXW01,,;").size();  // Name + command

struct Macro {
    uint8_t id = 0;  // 1-50
    char name[kMacroNameMax + 1] = "";
    char command[kMacroCommandMax + 1] = "";  // As ARCI keeps it: '|' between the commands
};

using KeyPlaces = std::array<uint8_t, kKeyPlaceCount>;  // The macro on each place, 0 when it is empty

enum class MacroError : uint8_t {
    None,
    BadId,          // Not 1-50
    NameMissing,
    NameCharacter,  // ',' ';' or '|' in the name
    NameTooLong,    // More than kMacroNameMax
    TextsTooLong,   // Name and command together are more than kMacroTextsMax
};

// Both are ready for uart_write_message(). Empty when there is nothing to send
struct MacroFrame {
    char text[kMacroMessageMax + 1] = "";
};
struct KeyFrames {
    char text[kKeyPlaceCount][sizeof("MXA10,05;")] = {};
    int count = 0;
};

struct MacroOrder {
    std::array<uint8_t, kMacroCount> ids = {};
    int count = 0;
};

struct EditText {
    char text[kMacroCommandMax + 2] = "";
};

// The command as it is typed: a ';' after each part
EditText command_to_edit(const Macro &macro);

// About 5 KB
class MacroStore {
public:
    // What ARCI answered. A macro without name and command does not exist
    void set(const Macro &macro);
    void set_places(const KeyPlaces &places);
    void set_place(int place, uint8_t id);

    // Changes made here. They count at once, and the frames tell ARCI
    MacroError save(uint8_t id, std::string_view name, std::string_view typed_command, MacroFrame &frame);
    // To one place, away from all others. Place 0: on no key
    KeyFrames move(uint8_t id, int place);
    MacroFrame erase(uint8_t id);

    // Null when there is none
    const Macro *find(uint8_t id) const;
    const Macro *on_place(int place) const;
    int place_of(uint8_t id) const;  // The first one, 0 when it is on no key
    // The lowest number that ARCI said is empty, 0 when there is none. A number without an answer can hold a
    // macro, and a new one would overwrite it
    uint8_t free_id() const;
    MacroOrder order() const;        // For a list: by place, then those without a key by number
    // Another number each time a key gets something else to do, also where a cut name does not show it
    uint32_t key_changes() const { return key_changes_; }

private:
    void keep(const Macro &macro);
    void put_on_place(int place, uint8_t id);

    std::array<Macro, kMacroCount> macros_ = {};  // Number 1 comes first
    std::bitset<kMacroCount> answered_;           // Numbers of which ARCI told what they hold
    KeyPlaces places_ = {};
    uint32_t key_changes_ = 0;
};

}  // namespace radio
