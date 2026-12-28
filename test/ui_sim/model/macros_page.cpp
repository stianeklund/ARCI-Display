// The macros page on top of the real macro store: touches it like a finger does, and checks what ARCI is told.
#include <malloc.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <vector>

#include "radio/macro_store.h"
#include "screen.h"
#include "settings/macros_page.h"
#include "settings/settings_frame.h"

using namespace ui;

static_assert(kMacrosMax == radio::kMacroCount && kMacroPlaces == radio::kKeyPlaceCount);
static_assert(kMacroNameMax == radio::kMacroNameMax && kMacroTextsMax == radio::kMacroTextsMax);
static_assert(kMacroTypedMax + 1 == sizeof(radio::EditText));

static int failures = 0;

#define CHECK(condition, ...)                          \
    do {                                               \
        if (!(condition)) {                            \
            failures++;                                \
            std::printf("FAILED line %d: ", __LINE__); \
            std::printf(__VA_ARGS__);                  \
            std::printf("\n");                         \
        }                                              \
    } while (0)

static constexpr float kRight = kWidth - 16;
static constexpr Point kFKeys = {260, 78}, kAllMacros = {420, 78}, kNew = {kRight - 40, 78}, kRefresh = {kRight - 144, 78}, kCancelChoose = {250, 78};
static constexpr Point kNoMacro = {290, 446}, kEditMacro = {430, 446};
static constexpr Point kBack = {kRight - 164, 446}, kForward = {kRight - 32, 446};
static constexpr Point kDelete = {kRight - 332, 28}, kCancel = {kRight - 190, 28}, kSave = {kRight - 60, 28};
static constexpr Point kName = {300, 94}, kPlaceBox = {kRight - 20, 94}, kCommand = {kRight - 4, 162}, kNoKey = {kRight - 60, 446};
static constexpr Point kDel = {kRight - 60, 232}, kLeft = {kRight - 90, 300}, kRightKey = {kRight - 28, 300};
static constexpr Point kKeepIt = {kWidth / 2 - 160, 320}, kYes = {kWidth / 2 + 160, 320};
static constexpr char kLetters[] = "1234567890QWERTYUIOPASDFGHJKL;/-ZXCVBNM.+? ";
static_assert(sizeof kLetters - 1 == MacroKeyboard::kLetterCount);

static constexpr Point key_place(int place) { return {place > 6 ? kRight - 100 : 400, 158 + (place - 1) % 6 * 57.3f}; }
static constexpr Point editor_place(int place) {
    return {kWidth * (88 + 148 * ((place - 1) % 6)) / 905, place > 6 ? 364.0f : 262.0f};
}

// Does what macro_library and the settings do
struct Owner {
    lv_obj_t *screen = nullptr;
    SettingsFrame frame;
    MacrosPage page;
    radio::MacroStore store;
    bool link = true, asking = false;
    int refused = 0, refreshed = 0;
    std::vector<std::string> sent;
    radio::MacroError error = radio::MacroError::None;

    void show() {
        MacrosData data;
        for (int id = 1; id <= radio::kMacroCount; id++) {
            const radio::Macro *macro = store.find(id);
            if (macro == nullptr) continue;
            data.macros[data.count++] = {macro->id, static_cast<uint8_t>(store.place_of(id)), macro->name, macro->command};
        }
        for (int place = 1; place <= kMacroPlaces; place++) {
            const radio::Macro *macro = store.on_place(place);
            data.places[place - 1] = macro != nullptr ? macro->id : 0;
        }
        data.free_id = store.free_id();
        data.link = link;
        data.asking = asking;
        page.show(data);
    }

    static Owner &self(void *owner) { return *static_cast<Owner *>(owner); }
    static void on_save(void *owner, const MacroTexts &texts) {
        radio::MacroFrame frame;
        self(owner).error = self(owner).store.save(texts.id, texts.name, texts.command, frame);
        self(owner).sent.push_back(frame.text);
        self(owner).show();
    }
    static void on_move(void *owner, uint8_t id, int place) {
        const radio::KeyFrames frames = self(owner).store.move(id, place);
        for (int i = 0; i < frames.count; i++) self(owner).sent.push_back(frames.text[i]);
        self(owner).show();
    }
    static void on_erase(void *owner, uint8_t id) {
        self(owner).sent.push_back(self(owner).store.erase(id).text);
        self(owner).show();
    }
    static void on_refused(void *owner) { self(owner).refused++; }
    static void on_refresh(void *owner) { self(owner).refreshed++; }

    void open() { page.open(screen, {{on_save, this}, {on_move, this}, {on_erase, this}, {on_refresh, this}, {on_refused, this}}); }
};

static Owner owner;

static void set(int id, int place, const char *name, const char *command) {
    radio::Macro macro;
    macro.id = static_cast<uint8_t>(id);
    std::snprintf(macro.name, sizeof macro.name, "%s", name);
    std::snprintf(macro.command, sizeof macro.command, "%s", command);
    owner.store.set(macro);
    if (place != 0) owner.store.set_place(place, macro.id);
}

// Opens the page again, with the macros of the design
static void start() {
    owner.store = {};
    for (int id = 10; id <= kMacrosMax; id++) set(id, 0, "", "");
    set(1, 1, "20M FT8", "FA00014074000|MD2|DA1");
    set(2, 2, "10M FT8", "FA00028074000|MD2|DA1");
    set(3, 3, "30M CW", "FA00010105000|MD3");
    set(4, 4, "CQ CALL", "KY CQ CQ");
    set(5, 5, "TNX 73", "KY TNX 73");
    set(6, 0, "40M SSB", "FA00007200000|MD1");
    set(7, 7, "40M FT8", "FA00007074000|MD2|DA1");
    set(8, 9, "20M CW", "FA00014020000|MD3");
    set(9, 10, "CQ CONTEST", "KY CQ TEST");
    owner.link = true;
    owner.refused = 0;
    owner.sent.clear();
    owner.open();
    owner.show();
    sim_run(40);
}

static void finger(bool down, Point at) {
    sim_touch(down, static_cast<int>(std::floor(at.x * kScale)), static_cast<int>(std::floor(at.y * kScale)));
    sim_run(40);
}

static void quick_tap(Point at) {
    finger(true, at);
    finger(false, at);
}

// Longer than the time in which a new page ignores touch
static void tap(Point at) {
    sim_run(420);
    quick_tap(at);
}

static void type(const char *text) {
    for (; *text != 0; text++) {
        const Rect key = MacroKeyboard::letter_area(static_cast<int>(std::strchr(kLetters, *text) - kLetters));
        quick_tap({key.x + key.w / 2, key.y + key.h / 2});
    }
}

// What is drawn after a change must be the same as when all is drawn
static void check_picture(int step) {
    sim_run(40);
    const std::vector<uint16_t> now = picture();
    lv_obj_invalidate(owner.screen);
    sim_run(40);
    CHECK(now == picture(), "step %d: a part of the screen was not drawn again", step);
}

static std::string sent() {
    std::string all;
    for (const std::string &frame : owner.sent) all += frame + " ";
    owner.sent.clear();
    return all;
}

#define CHECK_SENT(wanted)                                                              \
    do {                                                                                \
        const std::string all = sent();                                                 \
        CHECK(all == (wanted), "sent \"%s\", not \"%s\"", all.c_str(), wanted);         \
    } while (0)

static void open_editor(int place) {
    start();
    tap(key_place(place));
    tap(kEditMacro);
}

// Opens a new macro, which is number 10
static void open_new() {
    start();
    tap(kAllMacros);
    tap(kNew);
}

static void check_moves() {
    start();
    tap(key_place(3));
    tap({400, 124});  // The first in the list: 40M SSB
    CHECK_SENT("MXA3,06; ");
    tap(key_place(2));  // The macro of F2 is replaced by the one of F1
    tap({400, 124 + 56});
    CHECK_SENT("MXA1,00; MXA2,01; ");
    CHECK(owner.store.on_place(1) == nullptr && owner.store.place_of(1) == 2, "20M FT8 is not on F2 alone");
    tap(key_place(2));
    tap(kNoMacro);
    CHECK_SENT("MXA2,00; ");
    tap(key_place(8));  // An empty place
    tap(kNoMacro);
    CHECK_SENT("");
    tap(key_place(10));
    tap(kCancelChoose);
    CHECK_SENT("");
    tap(key_place(4));  // The macro that is there already. 6 without a key, F3 and F1 hold come before it
    owner.sent.clear();
    tap(kCancelChoose);

    // With the F-key of the editor
    open_editor(4);
    tap(kPlaceBox);
    tap(editor_place(9));
    CHECK_SENT("");
    tap(kSave);
    CHECK_SENT("MXA4,00; MXA9,04; ");
    CHECK(owner.store.place_of(8) == 0, "20M CW is still on a key");
    open_editor(4);
    tap(kPlaceBox);
    tap(kNoKey);
    tap(kSave);
    CHECK_SENT("MXA4,00; ");
}

static void check_refresh() {
    start();
    for (const Point view : {kFKeys, kAllMacros}) {
        tap(view);
        owner.refreshed = owner.refused = 0;
        owner.asking = false;
        owner.show();
        const auto usual = picture();
        tap(kRefresh);
        CHECK(owner.refreshed == 1 && owner.refused == 0, "REFRESH reports %d times", owner.refreshed);
        owner.asking = true;
        owner.show();
        check_picture(1);
        CHECK(usual != picture(), "REFRESH does not look busy");
        tap(kRefresh);
        CHECK(owner.refreshed == 1 && owner.refused == 0, "REFRESH answers while the macros are being asked");
        owner.link = false;
        owner.asking = false;
        owner.show();
        tap(kRefresh);
        CHECK(owner.refreshed == 1 && owner.refused == 1, "REFRESH is not refused without the link");
        owner.link = true;
        owner.show();
        check_picture(2);
        CHECK(usual == picture(), "REFRESH does not come back as it was");
    }
    // Not where a macro is chosen, and not in the editor
    tap(kFKeys);
    owner.refreshed = 0;
    tap(key_place(3));
    tap(kRefresh);
    tap(kCancelChoose);
    tap(kAllMacros);
    tap(kNew);
    tap(kRefresh);
    CHECK(owner.refreshed == 0, "REFRESH is there on another page");
    CHECK_SENT("");
}

static void check_all_places() {
    for (int place = 1; place <= kMacroPlaces; place++) {
        open_new();
        type("A");
        tap(kCommand);
        type("B;");
        tap(kPlaceBox);
        tap(editor_place(place));
        tap(kSave);
        char wanted[40];
        std::snprintf(wanted, sizeof wanted, "MXW10,A,B; MXA%s%d,10; ", place >= 10 ? "1" : "", place % 10);
        CHECK_SENT(wanted);
        // The same key on the page of the F-keys
        tap(kFKeys);
        tap(key_place(place));
        tap(kNoMacro);
        std::snprintf(wanted, sizeof wanted, "MXA%s%d,00; ", place >= 10 ? "1" : "", place % 10);
        CHECK_SENT(wanted);
    }
}

static void check_typing() {
    // Each key, in its middle and on the last pixel of its corners
    for (int i = 0; i < MacroKeyboard::kLetterCount; i++) {
        open_new();
        type("X");
        tap(kCommand);
        const lv_area_t area = to_px(MacroKeyboard::letter_area(i));
        const float left = (area.x1 + 0.5f) / kScale, right = (area.x2 + 0.5f) / kScale;
        const float top = (area.y1 + 0.5f) / kScale, bottom = (area.y2 + 0.5f) / kScale;
        type("A");
        for (const Point &at : {Point{(left + right) / 2, (top + bottom) / 2}, Point{left, top}, Point{right, bottom}}) tap(at);
        type("Z;");
        tap(kSave);
        std::string wanted = "MXW10,X,A" + std::string(3, kLetters[i]) + "Z; ";
        if (kLetters[i] == ';') wanted = "MXW10,X,A|Z; ";
        CHECK_SENT(wanted.c_str());
    }
    open_new();
    type("A;B");  // Not possible in a name
    tap(kCommand);
    type("MD1;");
    tap(kSave);
    CHECK_SENT("MXW10,AB,MD1; ");

    // A letter does not repeat, and the finger may slide off it
    open_new();
    finger(true, {40, 232});
    sim_run(2000);
    finger(true, {200, 232});
    finger(false, {200, 232});
    tap(kCommand);
    type("X;");
    tap(kSave);
    CHECK_SENT("MXW10,1,X; ");
}

static void check_cursor() {
    open_editor(3);  // 30M CW
    tap({28 + text_width("30M", TextSize::k28), kName.y});
    type("XY");
    tap(kLeft);
    type("-");
    tap(kRightKey);
    tap(kDel);
    tap(kSave);
    CHECK_SENT("MXW03,30MX- CW,FA00010105000|MD3; ");

    // To both ends and no further
    open_editor(3);
    for (int i = 0; i < 10; i++) tap(kLeft);
    tap(kDel);
    type("A");
    for (int i = 0; i < 12; i++) tap(kRightKey);
    type("Z");
    tap(kSave);
    CHECK_SENT("MXW03,A30M CWZ,FA00010105000|MD3; ");

    // DEL and the arrows repeat while they are held, the first time after 450 ms
    open_editor(3);
    finger(true, kDel);
    sim_run(360);
    finger(false, kDel);
    type("/");
    tap(kSave);
    CHECK_SENT("MXW03,30M C/,FA00010105000|MD3; ");
    open_editor(3);
    finger(true, kLeft);
    sim_run(2000);
    finger(false, kLeft);
    type("/");
    finger(true, kRightKey);
    sim_run(2000);
    finger(false, kRightKey);
    type("+");
    tap(kSave);
    CHECK_SENT("MXW03,/30M CW+,FA00010105000|MD3; ");
    open_editor(3);
    finger(true, kDel);
    sim_run(2000);
    finger(false, kDel);
    tap(kSave);  // A name is missing
    CHECK_SENT("");
    type("N");
    tap(kSave);
    CHECK_SENT("MXW03,N,FA00010105000|MD3; ");
}

// The names of the PC are UTF-8, where such a letter has two bytes
static void check_letters_with_accents() {
    const auto open = [] {
        start();
        set(3, 3, "SKJÅK", "MD3");
        owner.show();
        tap(key_place(3));
        tap(kEditMacro);
    };
    const auto press = [](Point at) {
        tap(at);
        check_picture(0);
    };
    open();
    press(kDel);
    press(kDel);
    tap(kSave);
    CHECK_SENT("MXW03,SKJ,MD3; ");
    open();
    press(kLeft);
    press(kLeft);
    type("X");
    press(kRightKey);
    type("Y");
    tap(kSave);
    CHECK_SENT("MXW03,SKJXÅYK,MD3; ");
    for (const float part : {0.25f, 0.75f}) {  // Touches both halves of the letter
        open();
        const float left = text_width("SKJ", TextSize::k28), width = text_width("Å", TextSize::k28);
        press({28 + left + part * width, kName.y});
        type("X");
        tap(kSave);
        CHECK_SENT(part < 0.5f ? "MXW03,SKJXÅK,MD3; " : "MXW03,SKJÅXK,MD3; ");
    }
    // The name in the question before it is deleted
    CHECK(std::strcmp(quoted_name("ØÆÅ 23 45 78 ABCDEFGHIJK").text, "ØÆÅ 23 45 78 ABCDEFGHIJK") == 0, "24 letters fit");
    CHECK(std::strcmp(quoted_name("ABCDEFGHIJKLMNOPQRSTUVÅWX").text, "ABCDEFGHIJKLMNOPQRSTUVÅ…") == 0, "25 do not: %s",
          quoted_name("ABCDEFGHIJKLMNOPQRSTUVÅWX").text);
    CHECK(std::strcmp(quoted_name("ABCDEFGHIJKLMNOPQRSTUV WXYZ").text, "ABCDEFGHIJKLMNOPQRSTUV…") == 0, "a space at the end");
}

static void check_limits() {
    open_new();
    for (int i = 0; i < 40; i++) type("N");
    tap(kCommand);
    for (int i = 0; i < 30; i++) type("C");
    type(";");
    tap(kSave);
    // 31 and 22. The last ';' is not counted, because it is not sent
    CHECK_SENT(("MXW10," + std::string(31, 'N') + "," + std::string(22, 'C') + "; ").c_str());

    // A '?' at the end of a part is sent with a space
    open_new();
    type("N");
    tap(kCommand);
    for (int i = 0; i < 49; i++) type("C");
    type("???");
    type(";");
    tap(kSave);
    CHECK_SENT(("MXW10,N," + std::string(49, 'C') + "?? ; ").c_str());

    // The PC allows more. That can be made shorter, and moved as it is
    const std::string longest = "KY " + std::string(60, 'X');
    start();
    set(4, 4, "CQ CALL", longest.c_str());
    owner.show();
    tap(key_place(4));
    tap(kEditMacro);
    tap(kPlaceBox);
    tap(editor_place(6));
    tap(kSave);
    CHECK_SENT("MXA4,00; MXA6,04; ");
    tap(key_place(6));
    tap(kEditMacro);
    tap(kCommand);
    type("A");
    tap(kDel);
    tap(kSave);
    CHECK_SENT("");
    for (int i = 0; i < 17; i++) tap(kDel);  // 7 + 63 + ';', and 53 are possible
    type(";A");
    tap(kSave);
    CHECK_SENT(("MXW04,CQ CALL,KY " + std::string(43, 'X') + "; ").c_str());

    // No number is free
    start();
    for (int id = 10; id <= kMacrosMax; id++) set(id, 0, "M", "MD1");
    owner.show();
    tap(kNew);
    type("ABC");
    tap(kSave);
    CHECK_SENT("");
}

static void check_unsaved() {
    open_editor(3);
    const std::vector<uint16_t> before = picture();
    type("ABC");
    tap(kCommand);
    type("MD1;");
    tap(kPlaceBox);
    tap(editor_place(1));
    tap(kDelete);
    tap(kKeepIt);
    tap(kSave);  // Everything is still there
    CHECK_SENT("MXW03,30M CWABC,FA00010105000|MD3|MD1; MXA3,00; MXA1,03; ");

    open_editor(3);
    type("ABC");
    tap(kCancel);  // Back in the list
    CHECK_SENT("");
    tap(kEditMacro);
    CHECK(picture() == before, "a cancelled text is still there");
    tap(kSave);  // Nothing is changed, so nothing is sent
    CHECK_SENT("");

    // Something is missing: SAVE goes there instead
    open_new();
    tap(kCommand);
    type("MD1");
    tap(kSave);
    type("N");
    tap(kSave);
    type(";");
    tap(kSave);
    CHECK_SENT("MXW10,N,MD1; ");
}

static void check_delete() {
    open_editor(3);
    tap(kDelete);
    CHECK_SENT("");
    owner.link = false;
    owner.show();
    tap(kYes);
    CHECK_SENT("");
    CHECK(owner.refused == 1, "refused %d times", owner.refused);
    owner.link = true;
    owner.show();
    tap(kYes);
    CHECK_SENT("MXD03; ");
    CHECK(owner.store.on_place(3) == nullptr, "F3 still has a macro");
    tap(kCancelChoose);
    tap(key_place(3));
    tap({400, 124});
    CHECK_SENT("MXA3,06; ");

    // The PC deletes the one that is open
    open_editor(4);
    tap(kDelete);
    set(4, 0, "", "");
    owner.show();
    sim_run(40);
    tap(kCancelChoose);
    CHECK_SENT("");
    tap(key_place(4));
    tap({400, 124});
    CHECK_SENT("MXA4,06; ");
}

static void check_pages() {
    start();
    char name[12];
    for (int id = 10; id <= kMacrosMax; id++) {
        std::snprintf(name, sizeof name, "M%d", id);
        set(id, 0, name, "MD1");
    }
    owner.show();
    tap(kAllMacros);
    // Ten on a page. Number 6 and 10 to 50 come first, then the F-keys
    static constexpr int kPages[] = {6, 19, 29, 39, 49};
    tap(kBack);
    for (int i = 0; i < 7; i++) {
        tap({400, 124});
        tap(kCommand);
        type("MD2;");
        tap(kSave);
        char wanted[12];
        std::snprintf(wanted, sizeof wanted, "MXW%02d,", kPages[std::min(i, 4)]);
        const std::string all = sent();
        CHECK(all.starts_with(wanted), "page %d starts with %s", i + 1, all.c_str());
        tap(kForward);  // The page is still the same after the editor
    }
    for (int i = 0; i < 3; i++) tap(kBack);
    tap({400, 124});
    tap(kCommand);
    type("MD3;");
    tap(kSave);
    const std::string all = sent();
    CHECK(all.starts_with("MXW19,"), "three pages back is %s", all.c_str());
}

static void check_link_lost() {
    start();
    owner.link = false;
    owner.show();
    tap(kNew);
    tap(key_place(3));
    tap({400, 124});
    tap(kNoMacro);
    CHECK(owner.refused == 3, "refused %d times, not 3", owner.refused);
    tap(kEditMacro);
    type("A");
    tap(kSave);
    tap(kDelete);
    CHECK(owner.refused == 5, "refused %d times, not 5", owner.refused);
    CHECK_SENT("");
    owner.link = true;
    owner.show();
    tap(kSave);
    CHECK_SENT("MXW03,30M CWA,FA00010105000|MD3; ");
}

// What the PC changes in the meantime
static void check_changes_from_outside() {
    open_editor(3);
    type("A");
    set(3, 0, "FROM PC", "MD5");
    owner.store.move(3, 6);
    owner.show();
    type("B");
    tap(kSave);
    CHECK_SENT("MXW03,30M CWAB,FA00010105000|MD3; ");
    CHECK(owner.store.place_of(3) == 6, "the F-key of the PC is lost");

    open_editor(3);
    tap(kPlaceBox);
    tap(editor_place(8));
    set(3, 0, "FROM PC", "MD5");
    owner.show();
    tap(kSave);
    CHECK_SENT("MXA3,00; MXA8,03; ");
    CHECK(std::strcmp(owner.store.find(3)->name, "FROM PC") == 0, "the name of the PC is lost");
}

// A finger that stays down does not press what appears under it
static void check_held_finger() {
    start();
    const Point at = {400, 240};  // F3, later a macro in the list
    finger(true, at);
    sim_run(3000);
    finger(true, {402, 300});
    sim_run(1000);
    finger(false, at);
    CHECK_SENT("");
    finger(true, kEditMacro);
    sim_run(3000);
    finger(false, kEditMacro);
    tap(kSave);
    CHECK_SENT("");
    open_editor(3);
    sim_run(420);
    finger(true, kDelete);
    sim_run(3000);
    finger(true, kYes);
    finger(false, kYes);
    CHECK_SENT("");
    tap(kYes);
    CHECK_SENT("MXD03; ");
}

// The second touch of a double tap, on what the first one brought
static void check_double_taps() {
    for (const int pause : {0, 120, 250}) {
        for (int place = 1; place <= kMacroPlaces; place++) {
            start();
            tap(key_place(place));
            sim_run(pause);
            quick_tap(key_place(place));
            CHECK_SENT("");
            tap(kCancelChoose);  // The list is still open
            sim_run(pause);
            quick_tap(kCancelChoose);
            tap(key_place(place));
            quick_tap(kNoMacro);
            CHECK_SENT("");
        }
        open_editor(3);
        tap(kDelete);
        sim_run(pause);
        quick_tap(kYes);
        CHECK_SENT("");
        tap(kYes);
        CHECK_SENT("MXD03; ");
    }
}

static void check_random_touches() {
    start();
    std::mt19937 random(1);
    const auto below = [&](int count) { return static_cast<int>(random() % count); };
    static constexpr Point kPlaces[] = {kFKeys, kAllMacros, kNew,     kNoMacro,  kEditMacro, kBack,     kForward, kDelete, kCancel, kSave,
                                        kName,  kPlaceBox,  kCommand, kNoKey,    kDel,       kLeft,     kRightKey, kKeepIt, kYes, kSave};
    for (int step = 0; step < 6000 && failures == 0; step++) {
        if (owner.store.order().count < 4) start();
        const int kind = below(10);
        if (kind < 3) tap(kPlaces[below(std::size(kPlaces))]);
        else if (kind < 9) tap({static_cast<float>(below(static_cast<int>(kWidth - 200))) + 200, static_cast<float>(below(410)) + 62});
        else if (below(6) == 0) set(1 + below(50), below(13), (const char *[]){"PC MACRO WITH A LONG NAME 123", "ØÆÅ PÅ ØÆÅ PÅ ØÆÅÅÅ", "PC"}[below(3)], below(2) ? "KY A" : "MD1|FA00014000000|MD2|KY ABCDEFGHIJKLMNOPQRSTUVW?");
        else owner.link = below(4) != 0;
        if (kind == 9) owner.show();
        check_picture(step);
        CHECK(owner.error == radio::MacroError::None, "step %d: the store refuses what the editor allows", step);
        for (const std::string &frame : owner.sent) {
            CHECK(!frame.empty() && frame.size() <= radio::kMacroMessageMax, "step %d: \"%s\" is sent", step, frame.c_str());
        }
        owner.sent.clear();
    }
}

// The editor counts and edits exactly as the store does
static void check_same_rules() {
    std::mt19937 random(2);
    static constexpr char kSome[] = "A; ?B |1";
    for (int i = 0; i < 200000 && failures == 0; i++) {
        std::string typed(random() % 50, 0);
        for (char &letter : typed) letter = kSome[random() % (sizeof kSome - 1)];
        radio::MacroStore store;
        radio::MacroFrame frame;
        if (store.save(1, "N", typed, frame) != radio::MacroError::None) continue;
        const radio::Macro &macro = *store.find(1);
        CHECK(texts_length("N", typed) == 1 + std::strlen(macro.command), "\"%s\" is counted wrong", typed.c_str());
        const MacroDraft draft = draft_of({1, 0, macro.name, macro.command});
        CHECK(std::strcmp(draft.command, radio::command_to_edit(macro).text) == 0, "\"%s\" is \"%s\" in the editor", macro.command,
              draft.command);
    }
}

static void check_cost() {
    const auto cost = [](const char *name, auto &&change, uint64_t most) {
        sim_run(40);
        sim_reset_stats();
        change();
        sim_run(40);
        const auto pixels = static_cast<uint64_t>(static_cast<float>(sim_stats.pixels) / (kScale * kScale));
        std::printf("%-26s %7llu px, %2u areas\n", name, static_cast<unsigned long long>(pixels), sim_stats.areas);
        CHECK(pixels <= most, "%s draws %llu pixels", name, static_cast<unsigned long long>(pixels));
    };
    start();
    cost("same data", [] { owner.show(); }, 0);
    cost("one macro changes", [] { set(3, 3, "31M CW", "MD3"); owner.show(); }, 20000);
    tap(kAllMacros);
    cost("same data in the list", [] { owner.show(); }, 0);
    open_editor(4);
    cost("same data in the editor", [] { owner.show(); }, 0);
    cost("a letter in the name", [] { type("A"); }, 2500);
    cost("cursor", [] { tap(kLeft); }, 2500);
    cost("to the commands", [] { tap(kCommand); }, 20000);
    cost("';' is missing", [] { type("A"); }, 12000);  // Also the note and SAVE
    cost("a letter in the commands", [] { type("A"); }, 2500);
    cost("BKSP", [] { tap(kDel); }, 2500);
    cost("to the name", [] { tap(kName); }, 20000);
    for (int i = 0; i < 20; i++) type("W");
    cost("letter in a small text", [] { type("W"); }, 20000);
}

static size_t heap_used() {
    size_t used = 0;
    _HEAPINFO entry = {};
    while (_heapwalk(&entry) == _HEAPOK) used += entry._useflag == _USEDENTRY ? entry._size : 0;
    return used;
}

static int object_count() {
    int count = 0;
    lv_obj_tree_walk(owner.screen, [](lv_obj_t *, void *n) { ++*static_cast<int *>(n); return LV_OBJ_TREE_WALK_NEXT; }, &count);
    return count;
}

static void check_memory() {
    start();
    tap(kAllMacros);
    owner.page.close();
    sim_run(40);
    const size_t empty = heap_used();
    const int objects = object_count();
    const auto used = [&](const char *name) {
        std::printf("%-26s %6zu bytes of heap, %2d objects\n", name, heap_used() - empty, object_count() - objects);
        CHECK(heap_used() - empty < 20 * 1024, "%s takes too much memory", name);
    };
    for (int round = 0; round < 2; round++) {
        start();
        if (round == 0) used("F-keys");
        tap(kAllMacros);
        if (round == 0) used("all macros");
        tap(kFKeys);
        tap(key_place(3));
        if (round == 0) used("choose");
        tap(kEditMacro);
        if (round == 0) used("editor with keyboard");
        tap(kDelete);
        if (round == 0) used("and the question");
        tap(kKeepIt);
        tap(kPlaceBox);
        if (round == 0) used("editor with places");
        owner.page.close();
        sim_run(40);
    }
    CHECK(object_count() == objects, "%d objects are left behind", object_count() - objects);
    CHECK(heap_used() <= empty + 512, "%zu bytes are left behind", heap_used() - empty);
}

int main() {
    start_display();
    owner.screen = create_screen();
    lv_screen_load(owner.screen);
    owner.frame.create(owner.screen, {}, {});
    owner.frame.show_section(Section::Macros);
    check_same_rules();
    check_moves();
    check_refresh();
    check_all_places();
    check_typing();
    check_cursor();
    check_letters_with_accents();
    check_limits();
    check_unsaved();
    check_delete();
    check_pages();
    check_link_lost();
    check_changes_from_outside();
    check_held_finger();
    check_cost();
    check_memory();
    check_double_taps();
    check_random_touches();
    std::printf("%s\n", failures == 0 ? "all macro checks passed" : "macro checks FAILED");
    return failures == 0 ? 0 : 1;
}
