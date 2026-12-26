// The macros page in the settings, with the macros of the design.
#include <cstdio>
#include <cstring>

#include "settings/macros_page.h"
#include "settings/settings_frame.h"
#include "sim.h"
#include "states.h"

using namespace ui;

namespace {

SettingsFrame frame;
MacrosPage page;

constexpr MacroItem kMacros[] = {
    {1, 1, "20M FT8", "FA00014074000|MD2|DA1"},  {2, 2, "10M FT8", "FA00028074000|MD2|DA1"},
    {3, 3, "30M CW", "FA00010105000|MD3"},       {4, 4, "CQ CALL", "KY CQ CQ"},
    {5, 5, "TNX 73", "KY TNX 73"},               {6, 0, "40M SSB", "FA00007200000|MD1"},
    {7, 7, "40M FT8", "FA00007074000|MD2|DA1"},  {8, 9, "20M CW", "FA00014020000|MD3"},
    {9, 10, "CQ CONTEST", "KY CQ TEST"}};

void add(MacrosData &data, const MacroItem &macro) {
    data.macros[data.count++] = macro;
    if (macro.place != 0) data.places[macro.place - 1] = macro.id;
}

MacrosData nine_macros() {
    MacrosData data;
    for (const MacroItem &macro : kMacros) add(data, macro);
    data.free_id = 10;
    data.link = true;
    return data;
}

// 41 more without an F-key. Every fourth transmits, and every fifth has a name that needs two lines
MacrosData fifty_macros() {
    static char names[kMacrosMax][32];
    MacrosData data = nine_macros();
    for (int id = 10; id <= kMacrosMax; id++) {
        std::snprintf(names[id - 1], sizeof names[0], id % 5 == 0 ? "CONTEST EXCHANGE MESSAGE %d" : "MEMORY %d", id);
        add(data, {static_cast<uint8_t>(id), 0, names[id - 1], id % 4 == 0 ? "KY TEST" : "MD3"});
    }
    data.free_id = 0;
    return data;
}

// Nothing here moves a macro: every state is reached by looking
constexpr MacrosActions kNoActions = {};

void tap(float x, float y) {
    sim_run(420);  // A new page ignores touch for 400 ms
    sim_touch(true, px(x), px(y));
    sim_run(40);
    sim_touch(false, px(x), px(y));
    sim_run(40);
}

void type(const char *text) {
    static constexpr char kLetters[] = "1234567890QWERTYUIOPASDFGHJKL;/-ZXCVBNM.+? ";
    for (; *text != 0; text++) {
        const Rect key = MacroKeyboard::letter_area(static_cast<int>(std::strchr(kLetters, *text) - kLetters));
        tap(key.x + key.w / 2, key.y + key.h / 2);
    }
}

constexpr float kBarY = 78, kAllMacros = 420, kRight = kWidth - 16;
constexpr float kFootY = 446;
constexpr float kNameY = 94, kCommandY = 162;

void open_place(int place) {
    const int row = (place - 1) % 6;
    tap(place > 6 ? kRight - 100 : 400, 158 + row * 57.3f);
}

// Cell in the list, down the left column first
void open_macro(int cell, int rows, float pitch) {
    tap(cell >= rows ? kRight - 100 : 400, 140 + static_cast<float>(cell % rows) * pitch);
}

}  // namespace

bool show_macros(lv_obj_t *screen, const char *state) {
    const auto is = [state](const char *name) { return std::strcmp(state, name) == 0; };
    const auto starts = [state](const char *text) { return std::strncmp(state, text, std::strlen(text)) == 0; };
    const bool refreshing = is("Settings_macros_refreshing"), updated = is("Settings_all_macros_updated");
    const bool settings = is("Settings_macros") || refreshing || updated || is("Settings_all_macros") || is("Settings_choose_macro") ||
                          is("Settings_macros_page_3") || is("Settings_long_macro_names") || is("Settings_choose_from_50_macros") ||
                          is("Settings_no_macros") || is("Settings_choose_without_link") || is("Settings_all_macros_without_link");
    if (!settings && !starts("Edit_macro") && !starts("New_macro") && !starts("Confirm_delete")) return false;

    const bool no_link = std::strstr(state, "without_link") != nullptr;
    const bool on_air = is("Edit_macro_unfinished") || is("Confirm_delete_long_name");
    const bool many = std::strstr(state, "50_macros") != nullptr || is("Settings_macros_page_3") ||
                      is("Settings_long_macro_names");
    MacrosData data = many ? fifty_macros() : nine_macros();
    data.link = !no_link;
    data.asking = refreshing;
    if (is("Settings_no_macros")) data = {.free_id = 1, .link = true};
    if (is("Edit_macro_long_name") || is("Edit_macro_no_F_key") || is("Confirm_delete_long_name")) {
        data.macros[5].name = "WWWWWWWWWW WWWWWWWWWW WWWWWWWWW";
        data.macros[5].command = "KY CQ CQ DE W1AW|MD3";
    }
    if (is("Edit_macro_long_command")) {
        data.macros[5].name = "W";
        data.macros[5].command = "KY WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW";
    }

    const StateMark mark = no_link ? StateMark::LinkLost : on_air ? StateMark::Transmit : StateMark::None;
    const char *message = is("Settings_all_macros_without_link") || is("Edit_macro_without_link") ? "LINK LOST"
                          : updated ? "UPDATED" : "";
    frame.create(screen, {}, {[](void *) {}});
    frame.show_section(Section::Macros);
    frame.show_mark(mark);
    frame.show_message({message, MessageKind::Toast});
    page.open(screen, kNoActions);
    page.show_mark(mark);
    page.show_message(message);
    page.show(data);
    lv_screen_load(screen);
    sim_run(40);

    // The order in the list: 40M SSB, 20M FT8, 40M FT8, 10M FT8, 30M CW / 20M CW, CQ CALL, CQ CONTEST, TNX 73
    constexpr int kSsb = 0, k30mCw = 4, kCqCall = 6, kRows = 5;
    constexpr float kPitch = 68;
    const bool edit_ssb = is("Edit_macro_F_key") || is("Edit_macro_long_name") || is("Edit_macro_long_command") ||
                          is("Edit_macro_no_F_key") || is("Confirm_delete_long_name");
    if (std::strstr(state, "Settings_all") != nullptr || is("Settings_no_macros") || is("Settings_macros_page_3") ||
        is("Settings_long_macro_names") || starts("Edit_macro") || starts("Confirm_delete")) {
        tap(kAllMacros, kBarY);
    }
    if (is("Settings_choose_macro") || is("Settings_choose_without_link")) open_place(3);
    if (is("Settings_choose_from_50_macros")) open_place(1);
    if (is("Settings_macros_page_3")) {
        tap(kRight - 32, kFootY);
        tap(kRight - 32, kFootY);
    }
    if (is("New_macro")) {
        open_place(6);
        tap(kRight - 40, kBarY);
    } else if (edit_ssb) {
        open_macro(kSsb, kRows, kPitch);
    } else if (is("Edit_macro_commands")) {
        open_macro(kCqCall, kRows, kPitch);
        tap(kRight - 20, kCommandY);
    } else if (!settings) {
        open_macro(k30mCw, kRows, kPitch);
    }
    if (is("Edit_macro_F_key") || is("Edit_macro_no_F_key")) tap(kRight - 20, kNameY);
    if (is("Edit_macro_F_key")) tap(kWidth * (88 + 148 * 3) / 905, 360);
    if (is("Edit_macro_long_command")) tap(kRight - 4, kCommandY);
    if (is("Edit_macro_unfinished")) {
        tap(kRight - 20, kCommandY);
        for (int i = 0; i < 4; i++) tap(kRight - 40, 230);
        type("KY T");
        tap(28 + text_width("FA00", TextSize::k28), kCommandY);
    }
    if (starts("Confirm_delete")) tap(kWidth - 16 - 128 - 120 - 136 + 50, 28);
    sim_reset_stats();
    lv_obj_invalidate(screen);
    return true;
}
