// The macros as the settings show them, and the rules for their texts. ARCI keeps and runs the macros.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace ui {

inline constexpr int kMacrosMax = 50;
inline constexpr int kMacroPlaces = 12;         // 1-6: F1 to F6 pressed, 7-12: F1 to F6 held
inline constexpr size_t kMacroNameMax = 31;
inline constexpr size_t kMacroTypedMax = 64;    // A command of ARCI, with a ';' at the end
inline constexpr size_t kMacroTextsMax = 53;    // Name and command together, as they are sent

struct MacroItem {
    uint8_t id = 0;
    uint8_t place = 0;         // The F-key it is on, 0 when it is on none
    const char *name = "";
    const char *command = "";  // As ARCI keeps it: '|' between the commands
};

// The texts must stay in memory until the next data
struct MacrosData {
    std::array<MacroItem, kMacrosMax> macros = {};
    int count = 0;
    std::array<uint8_t, kMacroPlaces> places = {};  // The macro on each place, 0 when it is empty
    uint8_t free_id = 0;                            // The number for a new macro, 0 when none is known to be free
    bool link = false;                              // Without it the macros can only be read
    bool asking = false;                            // ARCI is telling all of them

    const MacroItem *find(uint8_t id) const;
    const MacroItem *on_place(int place) const;
    bool known() const { return count > 0 || free_id != 0; }  // ARCI has answered
};

enum class MacroField : uint8_t { Name, Command, Place };

// What is being edited
struct MacroDraft {
    uint8_t id = 0;  // 0 for a new one
    uint8_t place = 0;
    MacroField field = MacroField::Name;  // The one in use
    char name[kMacroNameMax + 1] = "";
    char command[kMacroTypedMax + 1] = "";  // As it is typed: a ';' after each part
};
MacroDraft draft_of(const MacroItem &macro);

bool same_texts(const MacroDraft &a, const MacroDraft &b);

// The name for a question: at most 24 characters, otherwise cut and ended with "…"
struct QuotedName {
    char text[kMacroNameMax + 4] = "";
};
QuotedName quoted_name(const char *name);

// Why a draft cannot be saved, and where that is to be put right
struct Missing {
    MacroField field = MacroField::Name;
    const char *text = "";  // Empty when nothing is missing
};
// before: how it was when the editor opened. Texts of the PC that are not changed here are never wrong
Missing missing_in(const MacroDraft &draft, const MacroDraft &before);

// How much of kMacroTextsMax is used
size_t texts_length(std::string_view name, std::string_view command);

// Whether one of the commands puts the radio on the air. Takes ';' and '|' between them
bool transmits(std::string_view command);

const char *place_name(int place);  // "F1", "F1 hold" or "no F-key"

// Macros without an F-key first, because the F-key page does not show them. Then by F-key
std::array<uint8_t, kMacrosMax> list_order(const MacrosData &data);  // Indexes in data.macros

}  // namespace ui
