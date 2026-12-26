#include "macro_store.h"

#include <algorithm>
#include <cstring>

namespace radio {

namespace {

constexpr std::string_view kSeparators = ";|\r\n";

bool is_macro_id(int id) {
    return id >= 1 && id <= kMacroCount;
}

bool is_place(int place) {
    return place >= 1 && place <= kKeyPlaceCount;
}

bool exists(const Macro &macro) {
    return macro.name[0] != '\0' || macro.command[0] != '\0';
}

std::string_view without_spaces_around(std::string_view text) {
    const size_t first = text.find_first_not_of(' ');
    if (first == std::string_view::npos) return {};
    return text.substr(first, text.find_last_not_of(' ') - first + 1);
}

// Text for a fixed buffer, always closed with a zero. What does not fit is left out
class Writer {
public:
    Writer(char *out, size_t size) : out_(out), room_(size - 1) { *out_ = '\0'; }

    void add(std::string_view text) {
        for (const char c : text) add(c);
    }
    void add(char c) {
        if (room_ == 0) return;
        *out_++ = c;
        *out_ = '\0';
        --room_;
    }
    void add_two_digits(int value) {
        add(static_cast<char>('0' + value / 10));
        add(static_cast<char>('0' + value % 10));
    }

private:
    char *out_;
    size_t room_;
};

// ';' would end the frame, and the rest would go to the radio as live commands. ARCI uses '|' instead.
// ARCI does not understand commands with spaces around them, and takes a '?' before the end of a frame for an
// error of the radio: with a space behind it a CW text such as "KY QRZ?" is sent, and ARCI drops the space.
void write_command(std::string_view typed, Writer &out) {
    bool first = true;
    while (!typed.empty()) {
        const size_t end = typed.find_first_of(kSeparators);
        const std::string_view part = without_spaces_around(typed.substr(0, end));
        typed = end == std::string_view::npos ? std::string_view() : typed.substr(end + 1);
        if (part.empty()) continue;
        if (!first) out.add('|');
        out.add(part);
        if (part.ends_with('?')) out.add(' ');
        first = false;
    }
}

void add_key_frame(KeyFrames &frames, int place, int id) {
    char *text = frames.text[frames.count++];
    Writer out(text, sizeof(frames.text[0]));
    out.add("MXA");
    if (place >= 10) out.add('1');  // ARCI wants one digit for places below 10
    out.add(static_cast<char>('0' + place % 10));
    out.add(',');
    out.add_two_digits(id);
    out.add(';');
}

}  // namespace

EditText command_to_edit(const Macro &macro) {
    EditText result;
    Writer out(result.text, sizeof(result.text));
    std::string_view command = macro.command;
    while (!command.empty()) {
        const size_t end = std::min(command.find('|'), command.size());
        out.add(without_spaces_around(command.substr(0, end)));
        out.add(';');
        command.remove_prefix(std::min(end + 1, command.size()));
    }
    return result;
}

void MacroStore::keep(const Macro &macro) {
    Macro &kept = macros_[macro.id - 1];
    const bool same = strcmp(kept.name, macro.name) == 0 && strcmp(kept.command, macro.command) == 0;
    if (!same && place_of(macro.id) != 0) ++key_changes_;
    kept = macro;
    answered_.set(macro.id - 1);
}

void MacroStore::put_on_place(int place, uint8_t id) {
    if (places_[place - 1] == id) return;
    places_[place - 1] = id;
    ++key_changes_;
}

void MacroStore::set(const Macro &macro) {
    if (is_macro_id(macro.id)) keep(macro);
}

void MacroStore::set_places(const KeyPlaces &places) {
    for (int place = 1; place <= kKeyPlaceCount; ++place) put_on_place(place, places[place - 1]);
}

void MacroStore::set_place(int place, uint8_t id) {
    if (is_place(place)) put_on_place(place, id);
}

MacroError MacroStore::save(uint8_t id, std::string_view name, std::string_view typed_command, MacroFrame &frame) {
    frame = {};
    if (!is_macro_id(id)) return MacroError::BadId;
    name = without_spaces_around(name);
    if (name.empty()) return MacroError::NameMissing;
    if (name.find_first_of(",;|") != std::string_view::npos) return MacroError::NameCharacter;
    if (name.size() > kMacroNameMax) return MacroError::NameTooLong;

    Macro macro;
    macro.id = id;
    Writer(macro.name, sizeof(macro.name)).add(name);
    Writer command(macro.command, sizeof(macro.command));
    write_command(typed_command, command);
    if (name.size() + strlen(macro.command) > kMacroTextsMax) return MacroError::TextsTooLong;

    keep(macro);
    Writer out(frame.text, sizeof(frame.text));
    out.add("MXW");
    out.add_two_digits(id);
    out.add(',');
    out.add(macro.name);
    out.add(',');
    out.add(macro.command);
    out.add(';');
    return MacroError::None;
}

KeyFrames MacroStore::move(uint8_t id, int place) {
    KeyFrames frames;
    if (find(id) == nullptr || (place != 0 && !is_place(place))) return frames;

    // The old keys first: if a frame gets lost, a key without a macro is better than one that still runs it
    for (int old = 1; old <= kKeyPlaceCount; ++old) {
        if (old == place || places_[old - 1] != id) continue;
        put_on_place(old, 0);
        add_key_frame(frames, old, 0);
    }
    if (place != 0 && places_[place - 1] != id) {
        put_on_place(place, id);
        add_key_frame(frames, place, id);
    }
    return frames;
}

MacroFrame MacroStore::erase(uint8_t id) {
    MacroFrame frame;
    if (find(id) == nullptr) return frame;

    macros_[id - 1] = {};
    for (int place = 1; place <= kKeyPlaceCount; ++place) {
        if (places_[place - 1] == id) put_on_place(place, 0);  // ARCI does the same without being told
    }
    Writer out(frame.text, sizeof(frame.text));
    out.add("MXD");
    out.add_two_digits(id);
    out.add(';');
    return frame;
}

const Macro *MacroStore::find(uint8_t id) const {
    return is_macro_id(id) && exists(macros_[id - 1]) ? &macros_[id - 1] : nullptr;
}

const Macro *MacroStore::on_place(int place) const {
    return is_place(place) ? find(places_[place - 1]) : nullptr;
}

int MacroStore::place_of(uint8_t id) const {
    if (!is_macro_id(id)) return 0;
    for (int place = 1; place <= kKeyPlaceCount; ++place) {
        if (places_[place - 1] == id) return place;
    }
    return 0;
}

uint8_t MacroStore::free_id() const {
    for (int id = 1; id <= kMacroCount; ++id) {
        if (answered_[id - 1] && !exists(macros_[id - 1])) return static_cast<uint8_t>(id);
    }
    return 0;
}

MacroOrder MacroStore::order() const {
    MacroOrder order;
    for (int place = 1; place <= kKeyPlaceCount; ++place) {
        const Macro *macro = on_place(place);
        if (macro != nullptr && place_of(macro->id) == place) order.ids[order.count++] = macro->id;
    }
    for (const Macro &macro : macros_) {
        if (exists(macro) && place_of(macro.id) == 0) order.ids[order.count++] = macro.id;
    }
    return order;
}

}  // namespace radio
