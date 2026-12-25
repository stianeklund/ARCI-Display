#include "settings/macros_data.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "theme/typography.h"

namespace ui {
namespace {

constexpr std::string_view kSeparators = ";|";

constexpr const char *kPlaceNames[kMacroPlaces + 1] = {"no F-key", "F1",      "F2",      "F3",      "F4",      "F5",     "F6",
                                                       "F1 hold",  "F2 hold", "F3 hold", "F4 hold", "F5 hold", "F6 hold"};

constexpr bool is_digit(char c) { return c >= '0' && c <= '9'; }
constexpr char upper(char c) { return c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c; }

std::string_view trimmed(std::string_view text) {
    const size_t first = text.find_first_not_of(' ');
    if (first == std::string_view::npos) return {};
    return text.substr(first, text.find_last_not_of(' ') - first + 1);
}

// Takes the next command from the front, without the spaces around it
std::string_view take_command(std::string_view &commands) {
    const size_t end = std::min(commands.find_first_of(kSeparators), commands.size());
    const std::string_view command = trimmed(commands.substr(0, end));
    commands.remove_prefix(std::min(end + 1, commands.size()));
    return command;
}

bool starts_with(std::string_view command, std::string_view start) {
    return command.size() >= start.size() &&
           std::equal(start.begin(), start.end(), command.begin(), [](char a, char b) { return a == upper(b); });
}

bool command_transmits(std::string_view command) {
    const std::string_view rest = command.substr(std::min<size_t>(command.size(), 2));
    if (starts_with(command, "KY")) return !rest.empty() && rest != "0";  // Those two only ask or stop
    if (starts_with(command, "TX")) return rest.empty() || (rest.size() == 1 && rest[0] >= '0' && rest[0] <= '2');
    if (starts_with(command, "AC")) return rest.size() >= 3 && is_digit(rest[0]) && is_digit(rest[1]) && rest[2] == '1';
    return starts_with(command, "PB") && !rest.empty() && rest[0] >= '1' && rest[0] <= '5';
}

// Below zero when a comes first. Numbers count by their value: "9M" before "10M"
int compare_names(std::string_view a, std::string_view b) {
    while (!a.empty() && !b.empty()) {
        if (is_digit(a[0]) && is_digit(b[0])) {
            const auto take_number = [](std::string_view &text) {
                text.remove_prefix(std::min(text.find_first_not_of('0'), text.size()));
                const size_t end = std::find_if_not(text.begin(), text.end(), is_digit) - text.begin();
                const std::string_view number = text.substr(0, end);
                text.remove_prefix(end);
                return number;
            };
            const std::string_view first = take_number(a), second = take_number(b);
            if (first.size() != second.size()) return first.size() < second.size() ? -1 : 1;
            if (const int difference = first.compare(second); difference != 0) return difference;
            continue;
        }
        if (const int difference = upper(a[0]) - upper(b[0]); difference != 0) return difference;
        a.remove_prefix(1);
        b.remove_prefix(1);
    }
    return static_cast<int>(a.size()) - static_cast<int>(b.size());
}

// F1, F1 hold, F2, F2 hold and so on. 0 without an F-key
constexpr int place_rank(int place) { return place == 0 ? 0 : (place - 1) % 6 * 2 + (place > 6) + 1; }

}  // namespace

const MacroItem *MacrosData::find(uint8_t id) const {
    if (id == 0) return nullptr;
    const auto end = macros.begin() + count;
    const auto found = std::find_if(macros.begin(), end, [id](const MacroItem &macro) { return macro.id == id; });
    return found != end ? &*found : nullptr;
}

const MacroItem *MacrosData::on_place(int place) const {
    return place >= 1 && place <= kMacroPlaces ? find(places[place - 1]) : nullptr;
}

MacroDraft draft_of(const MacroItem &macro) {
    MacroDraft draft;
    draft.id = macro.id;
    draft.place = macro.place;
    std::snprintf(draft.name, sizeof draft.name, "%s", macro.name);
    size_t length = 0;
    for (std::string_view rest = macro.command; !rest.empty();) {
        const std::string_view command = take_command(rest);
        const size_t room = sizeof draft.command - 1 - length;
        if (command.empty() || command.size() + 1 > room) continue;
        std::memcpy(draft.command + length, command.data(), command.size());
        length += command.size();
        draft.command[length++] = ';';
    }
    return draft;
}

bool same_texts(const MacroDraft &a, const MacroDraft &b) {
    return std::strcmp(a.name, b.name) == 0 && std::strcmp(a.command, b.command) == 0;
}

QuotedName quoted_name(const char *name) {
    static constexpr int kMost = 24;
    int count = 0;
    const char *end = name;
    for (const char *at = name; next_character(at) != 0;) {
        if (++count < kMost) end = at;
    }
    while (end > name && end[-1] == ' ') end--;
    QuotedName quoted;
    if (count <= kMost) std::snprintf(quoted.text, sizeof quoted.text, "%s", name);
    else std::snprintf(quoted.text, sizeof quoted.text, "%.*s\xE2\x80\xA6", static_cast<int>(end - name), name);
    return quoted;
}

Missing missing_in(const MacroDraft &draft, const MacroDraft &before) {
    if (draft.id != 0 && same_texts(draft, before)) return {};
    const std::string_view name = draft.name, command = draft.command;
    if (trimmed(name).empty()) return {MacroField::Name, "Type a name"};
    if (name.find_first_of(",;|") != std::string_view::npos) return {MacroField::Name, "Not possible: , ; |"};
    if (command.find_first_not_of(" ;") == std::string_view::npos) return {MacroField::Command, "Type the commands"};
    if (texts_length(name, command) > kMacroTextsMax) return {MacroField::Command, "Too long"};
    const bool same_command = std::strcmp(draft.command, before.command) == 0;
    if (!same_command && !trimmed(command).ends_with(';')) return {MacroField::Command, "Needs ; at the end"};
    return {};
}

// The same as radio::MacroStore does with them. A '?' before a separator gets a space behind it there
size_t texts_length(std::string_view name, std::string_view command) {
    size_t length = 0;
    while (!command.empty()) {
        const std::string_view part = take_command(command);
        if (!part.empty()) length += (length > 0) + part.size() + part.ends_with('?');
    }
    return trimmed(name).size() + length;
}

bool transmits(std::string_view command) {
    while (!command.empty()) {
        if (command_transmits(take_command(command))) return true;
    }
    return false;
}

const char *place_name(int place) { return kPlaceNames[place >= 0 && place <= kMacroPlaces ? place : 0]; }

std::array<uint8_t, kMacrosMax> list_order(const MacrosData &data) {
    std::array<uint8_t, kMacrosMax> order = {};
    for (int i = 0; i < data.count; i++) order[i] = static_cast<uint8_t>(i);
    std::sort(order.begin(), order.begin() + data.count, [&data](uint8_t left, uint8_t right) {
        const MacroItem &a = data.macros[left], &b = data.macros[right];
        if (a.place != b.place) return place_rank(a.place) < place_rank(b.place);
        const int difference = compare_names(a.name, b.name);
        return difference != 0 ? difference < 0 : a.id < b.id;
    });
    return order;
}

}  // namespace ui
