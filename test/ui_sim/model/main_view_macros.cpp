// F-KEYS on the main screen: the strip that lets ARCI run the macros of F1 to F6. A macro can make the radio transmit, so
// this looks at every way a finger can go.
#include "model/growth.h"
#include "model/main_view_filter_bench.h"

#include "main_screen/strip_choices.h"

namespace {

using ui::KeyNamesShown;
using ui::MetersAtTop;

constexpr int kEmptyKey = 5;  // F6
constexpr ui::Point kWord = {ui::top_layout::half::kGearX - 60, 27};

ui::Point key_at(int key) {
    constexpr float kOptionsRight = ui::kWidth - 112 - 14, kPitch = (kOptionsRight - 16 + 6) / 3;
    return {16 + kPitch * (static_cast<float>(key % 3) + 0.5f), key < 3 ? 400.0f : 453.0f};
}
std::string run_of(int key) { return "MXE" + std::to_string(key + 1) + ";"; }

void open_macros() {
    touch(kWord);
    run_with_messages(500);
    check(strip_open(), "F-KEYS opens its strip");
}

void on_air() {
    event(Kind::Tx);
    event(Kind::MainMeter, 24);
    event(Kind::Swr, 4);
    event(Kind::Alc, 15);
    run_with_messages(300);
}
void receive() {
    event(Kind::Rx);
    event(Kind::MainMeter, 21);
    ssb_again();
}

void put_macro(int key, const char *name, const char *command) {
    radio::Macro macro = {.id = static_cast<uint8_t>(key + 1)};
    std::snprintf(macro.name, sizeof macro.name, "%s", name);
    std::snprintf(macro.command, sizeof macro.command, "%s", command);
    s_macros.set(macro);
}
// It comes to the display as an answer to a question of before
void tell_key(int key) { tell_macro(arci_macro_answer(s_macros, "MXR0" + std::to_string(key + 1) + ";")); }
void put_and_tell_macro(int key, const char *name, const char *command) {
    put_macro(key, name, command);
    tell_key(key);
}

// ---- Tests

void test_where_it_exists() {
    for (const MetersAtTop meters : {MetersAtTop::Three, MetersAtTop::OneLarge}) {
        for (const KeyNamesShown names : {KeyNamesShown::Press, KeyNamesShown::PressAndHold, KeyNamesShown::Off, KeyNamesShown::TouchKey}) {
            choose(radio_meters_at_top_subject, meters);
            choose(radio_key_names_shown_subject, names);
            run_with_messages(200);
            const std::string what = with_choices("SSB_receive");
            check_picture("SSB_receive", what);
            s_settings_opened = 0;
            take_sent();
            touch(kWord);
            const bool exists = meters == MetersAtTop::OneLarge && names == KeyNamesShown::TouchKey;
            check(strip_open() == exists, what + (exists ? " has no strip of the F-keys" : " has a strip of the F-keys"));
            check(take_sent().empty() && s_settings_opened == 0, what + ": opening it does something else too");
            close_strip();
        }
    }
    // From here on with one large meter and TOUCH KEY
}

void test_each_key() {
    for (int key = 0; key < ui::kFKeys; key++) {
        const std::string what = "F" + std::to_string(key + 1);
        open_macros();
        check_picture("Choose_F_key", what + ": the strip");
        take_sent();
        finger(true, key_at(key), 1200);
        check(take_sent().empty() && strip_open(), what + " runs before the finger is lifted");
        finger(false, key_at(key), 70);
        const std::string sent = take_sent();
        const bool empty = key == kEmptyKey;
        check(sent == (empty ? "" : run_of(key)), what + " sends " + sent);
        check(strip_open() == empty, what + (empty ? " is empty and closes the strip" : " leaves the strip open"));
        close_strip();
        check(take_sent().empty(), what + " sends more afterwards");
        check_picture("SSB_receive", what + ": closed");
    }
}

void test_a_finger_that_slides() {
    open_macros();
    take_sent();
    const ui::Point others[] = {{ui::kWidth / 2, 250}, {kClose.x, 440}, {300, 100}};
    const auto slide_to = [](ui::Point from, ui::Point to) {
        finger(true, from, 70);
        finger(true, to, 70);
        finger(false, to, 70);
        return take_sent();
    };
    for (int key = 0; key < ui::kFKeys; key++) {
        const std::string what = "F" + std::to_string(key + 1);
        for (const ui::Point &other : others) {
            check(slide_to(key_at(key), other).empty(), what + " runs though the finger slid off");
            check(slide_to(other, key_at(key)).empty(), what + " runs with a finger from elsewhere");
            if (!strip_open()) open_macros();  // The finger from CLOSE
        }
        for (int other = 0; other < ui::kFKeys; other++) {
            if (other != key) check(slide_to(key_at(key), key_at(other)).empty(), what + " to F" + std::to_string(other + 1) + " runs a macro");
        }
        check(strip_open(), what + ": sliding closes the strip");
    }

    // One finger that opens the strip and goes on to a key
    close_strip();
    take_sent();
    finger(true, kWord, 70);
    finger(true, key_at(3), 1000);
    finger(false, key_at(3), 70);
    check(take_sent().empty(), "a finger from the word F-KEYS runs a macro");
    close_strip();

    touch(kWord);
    touch(key_at(3));
    check(take_sent().empty() && strip_open(), "a key answers in the first 400 ms");
    close_strip();
}

void test_refused() {
    set(radio_lock_subject, 1);
    run_with_messages(100);
    take_sent();
    touch(kWord);
    check(!strip_open() && take_sent().empty(), "F-KEYS opens while locked");
    set(radio_lock_subject, 0);
    ssb_again();

    on_air();
    take_sent();
    touch(kWord);
    check(!strip_open() && take_sent().empty(), "F-KEYS opens on air");
    check_picture("Refused_on_air", "F-KEYS on air", "ON AIR");
    receive();

    // It closes, also under a finger
    const auto check_closed = [](const std::string &what) {
        finger(false, key_at(0), 70);
        check(!strip_open(), what + " does not close the strip");
        const std::string sent = take_sent();
        check(sent.find("MXE") == std::string::npos, what + ": a macro runs with " + sent);
    };
    for (const uint32_t ms : {100, 700}) {
        open_macros();
        finger(true, key_at(0), 70);
        on_air();
        sim_run(ms);
        check_closed("a transmission");
        receive();

        open_macros();
        finger(true, key_at(0), 70);
        set(radio_lock_subject, 1);
        run_with_messages(ms);
        check_closed("LOCK");
        set(radio_lock_subject, 0);
        ssb_again();

        open_macros();
        finger(true, key_at(0), 70);
        radio_off();
        sim_run(ms);
        check_closed("a radio that is off");
        radio_on();
        ssb_again();
    }

    open_macros();
    screensaver_request_backlight(0);
    run_with_messages(200);
    check(!strip_open(), "the strip stays when the display goes dark");
    screensaver_request_wake();
    ssb_again();

    open_macros();
    s_can_send = false;
    touch(key_at(0));
    check(strip_open(), "the strip closes though nothing could be sent");
    s_can_send = true;
    touch(key_at(0));
    check(take_sent() == run_of(0), "the next touch runs it");
    ssb_again();
}

void test_a_macro_that_changes_under_the_finger() {
    open_macros();
    take_sent();
    finger(true, key_at(1), 70);
    put_and_tell_macro(1, "CQ DX", "KY CQ DX");  // Changed at a PC
    run_with_messages(700);
    finger(false, key_at(1), 70);
    check(take_sent().empty() && strip_open(), "a macro runs that was not there when the finger came");
    check_picture("Choose_F_key", "the new macro is in the strip", "", [](MainScreenState &state) {
        state.strip.options[1].label = "CQ DX";
        state.strip.options[1].transmits = true;
    });
    run_with_messages(500);
    take_sent();
    touch(key_at(1));
    check(take_sent() == run_of(1), "the next finger runs it");
    run_with_messages(500);

    // The same answers again, as after a new question for all of them
    put_and_tell_macro(1, "10M FT8", "FA00014074000|MD2|DA1");
    open_macros();
    s_redrawn = 0;
    put_and_tell_macro(1, "10M FT8", "FA00014074000|MD2|DA1");
    run_with_messages(100);
    check(s_redrawn == 0, "an answer that says nothing new draws something");
    take_sent();
    touch(key_at(1));
    check(take_sent() == run_of(1), "an answer that says nothing new makes the keys ignore touch");
    ssb_again();

    // Taken off the key
    open_macros();
    s_macros.set_place(3, 0);
    tell_macro(arci_macro_answer(s_macros, "MXA;"));
    run_with_messages(600);
    take_sent();
    touch(key_at(2));
    check(take_sent().empty() && strip_open(), "a key whose macro was taken away sends something");
    s_macros.set_place(3, 3);
    tell_macro(arci_macro_answer(s_macros, "MXA;"));
    close_strip();
    check_picture("SSB_receive", "all macros are back");
}

// What the strip shows of a macro is not all of it
void test_a_change_that_cannot_be_seen() {
    struct Change {
        const char *what;
        const char *name, *command, *new_name, *new_command;
    };
    constexpr Change kChanges[] = {
        {"another command", "CALL", "TX0|KYold", "CALL", "TX0|PC100|KYnew"},
        {"another end of a long name", "CQ CONTEST LONG NAME ONE", "KY CQ", "CQ CONTEST LONG NAME TWO", "KY CQ"},
    };
    for (const Change &change : kChanges) {
        put_and_tell_macro(1, change.name, change.command);
        open_macros();
        take_sent();
        finger(true, key_at(1), 70);
        put_and_tell_macro(1, change.new_name, change.new_command);
        run_with_messages(700);
        finger(false, key_at(1), 70);
        const std::string sent = take_sent();
        check(sent.empty() && strip_open(), std::string("a macro with ") + change.what + " than at the touch: sends " + sent);
        run_with_messages(500);
        touch(key_at(1));
        check(take_sent() == run_of(1), std::string("the next touch does not run the macro with ") + change.what);
        run_with_messages(500);
    }
}

// The strip is drawn a little later than the store changes
void test_a_change_just_before_the_finger_is_lifted() {
    int runs = 0;
    for (uint32_t ms = 0; ms < 40; ms++) {
        put_and_tell_macro(1, "10M FT8", "FA00028074000|MD2|DA1");
        open_macros();
        finger(true, key_at(1), 100);
        take_sent();
        set(radio_af_gain_subject, 100 + static_cast<int>(ms));  // Draws, so the next change has to wait for the next picture
        sim_run(2);
        put_and_tell_macro(1, "CQ DX", "TX0|KY CQ DX");
        if (ms > 0) sim_run(ms);
        finger(false, key_at(1), 70);
        runs += !take_sent().empty();
        close_strip();
    }
    check(runs == 0, "a macro that came just before the finger was lifted ran " + std::to_string(runs) + " of 40 times");
    put_and_tell_macro(1, "10M FT8", "FA00014074000|MD2|DA1");
    ssb_again();
}

// ---- ARCI announces what was changed at a PC

void test_announced_changes() {
    put_and_tell_macro(1, "10M FT8", "FA00014074000|MD2|DA1");
    choose(radio_key_names_shown_subject, KeyNamesShown::Press);
    ssb_again();
    check_picture("SSB_receive", "the names above the keys");
    const auto names_of = [](MainScreenState &state) -> auto & { return state.key_names.pressed; };
    tell_macro("MXR02,CQ DX,TX0|KY CQ DX;");
    run_with_messages(100);
    check_picture("SSB_receive", "an announced name", "", [&](MainScreenState &state) { names_of(state)[1] = "CQ DX"; });
    tell_macro("MXA3,00;");
    run_with_messages(100);
    check_picture("SSB_receive", "an announced key without a macro", "", [&](MainScreenState &state) {
        names_of(state)[1] = "CQ DX";
        names_of(state)[2] = "";
    });
    const radio::MacroStore before = s_macros;
    s_macros.erase(5);
    s_macros_asked.clear();
    tell_macro("MXD05;");
    run_with_messages(100);
    check(s_macros_asked == "MXR05;MXA;", "an announced deletion asks " + s_macros_asked);
    s_macros = before;
    check(macro_library_store().find(5) == nullptr, "a macro that was deleted at a PC stays");
    tell_all_macros();
    choose(radio_key_names_shown_subject, KeyNamesShown::TouchKey);
    ssb_again();

    // The strip is open, with a finger on a key that gets another macro
    for (const char *change : {"MXR02,CQ DX,TX0|KY CQ DX;", "MXA2,04;"}) {
        open_macros();
        take_sent();
        finger(true, key_at(1), 70);
        tell_macro(change);
        run_with_messages(700);
        finger(false, key_at(1), 70);
        check(take_sent().empty() && strip_open(), std::string("a macro runs that came under the finger with ") + change);
        run_with_messages(100);
        const bool renamed = change[2] == 'R';
        check_picture("Choose_F_key", std::string("in the strip: ") + change, "", [&](MainScreenState &state) {
            state.strip.options[1].label = renamed ? "CQ DX" : "CQ CALL";
            state.strip.options[1].transmits = true;
        });
        tell_all_macros();
        close_strip();
    }
    check_picture("SSB_receive", "all announced changes are back");
    s_macros_asked.clear();
}

// ---- ARCI may also not tell it, so it is asked when the strip opens

constexpr char kAllQuestions[] = "MXA;MXR01;MXR02;MXR03;MXR04;MXR05;";
std::string take_asked() { return std::exchange(s_macros_asked, {}); }
bool lose_all(const std::string &) { return true; }
bool lose_none(const std::string &) { return false; }

void test_a_macro_changed_at_a_pc() {
    put_macro(1, "CQ DX", "TX0|KY CQ DX");
    s_macros.set_place(3, 0);
    take_asked();
    open_macros();
    const std::string asked = take_asked();
    check(asked == "MXA;MXR01;MXR02;MXR04;MXR05;", "opening the strip asks " + asked);
    check_picture("Choose_F_key", "what was changed at a PC is in the strip", "", [](MainScreenState &state) {
        state.strip.options[1].label = "CQ DX";
        state.strip.options[1].transmits = true;
        state.strip.options[2].label = "\u2014";
    });
    take_sent();
    touch(key_at(2));
    check(take_sent().empty(), "a key that was emptied at a PC runs something");
    touch(key_at(1));
    check(take_sent() == run_of(1), "the new macro runs");
    run_with_messages(5000);
    check(take_asked().empty(), "a closed strip asks on");

    put_macro(1, "10M FT8", "FA00014074000|MD2|DA1");
    s_macros.set_place(3, 3);
    open_macros();
    check(take_asked() == kAllQuestions, "the next opening does not ask again");
    check_picture("Choose_F_key", "changed back");
    close_strip();
}

void test_late_answers() {
    s_macro_answer_ms = 450;  // For each of the two messages
    put_macro(1, "CQ DX", "TX0|KY CQ DX");
    open_macros();
    check_picture("Choose_F_key_while_asked", "the keys before the answers");
    take_sent();
    for (int key = 0; key < ui::kFKeys; key++) touch(key_at(key));
    check(take_sent().empty() && strip_open(), "a key runs before the answers");
    finger(true, key_at(1), 700);
    finger(false, key_at(1), 70);
    check(take_sent().empty() && strip_open(), "a finger from before the answers runs a macro");
    run_with_messages(500);
    touch(key_at(1));
    check(take_sent() == run_of(1), "the keys stay blocked after late answers");
    put_and_tell_macro(1, "10M FT8", "FA00014074000|MD2|DA1");
    s_macro_answer_ms = 20;
    run_with_messages(3000);
}

void test_no_answers() {
    s_macro_answer_lost = lose_all;
    open_macros();
    run_with_messages(700);
    check_picture("Choose_F_key_without_an_answer", "without answers");
    take_sent();
    for (int key = 0; key < ui::kFKeys; key++) {
        run_with_messages(500);
        touch(key_at(key));
        check(take_sent().empty() && strip_open(), "a key runs without answers");
    }
    check_picture("Choose_F_key_without_an_answer", "a touch without answers", "NO ANSWER");
    take_asked();
    touch(kClose);
    check(!strip_open(), "CLOSE does not work without answers");
    run_with_messages(3000);
    check(take_asked().empty(), "it goes on to ask when the strip is closed");

    // They come later
    open_macros();
    run_with_messages(1500);
    s_macro_answer_lost = lose_none;
    run_with_messages(1200);
    check_picture("Choose_F_key", "the answers came after a while");
    take_sent();
    touch(key_at(0));
    check(take_sent() == run_of(0), "a key stays blocked though the answers came");
    ssb_again();
}

void test_one_answer_is_lost() {
    for (const char *lost : {"MXA;", "MXR04;"}) {
        static std::string s_lost;
        s_lost = lost;
        s_macro_answer_lost = [](const std::string &question) { return std::exchange(s_lost, question == s_lost ? "" : s_lost) == question; };
        take_asked();
        touch(kWord);
        run_with_messages(100);
        check_picture("Choose_F_key_while_asked", std::string("lost: ") + lost);
        run_with_messages(600);
        const std::string asked = take_asked();
        check(asked == (s_lost.empty() && lost[2] == 'A' ? std::string("MXA;") + kAllQuestions : std::string(kAllQuestions) + "MXR04;"),
              std::string("after the loss of ") + lost + " it asked " + asked);
        check_picture("Choose_F_key", std::string("answered in the end: ") + lost);
        close_strip();
    }
    s_macro_answer_lost = lose_none;
}

// The names above the keys below have to be right too
void test_all_macros_are_asked_when_the_link_returns() {
    put_macro(1, "CQ DX", "TX0|KY CQ DX");
    s_arci_answers = false;
    s_message = false;
    sim_run(40'000);
    check(radio_state() == ui::RadioState::NoLink, "the link is lost");
    take_asked();
    s_arci_answers = true;
    run_with_messages(5000);
    std::string all = "MXA;";
    for (int id = 1; id <= 50; id++) all += (id < 10 ? "MXR0" : "MXR") + std::to_string(id) + ";";
    const std::string asked = take_asked();
    check(asked == all, "with the link back it asks " + asked);
    const radio::Macro *macro = macro_library_store().on_place(2);
    check(macro != nullptr && std::string(macro->name) == "CQ DX", "the change at a PC is not known after the link came back");
    put_and_tell_macro(1, "10M FT8", "FA00014074000|MD2|DA1");
    ssb_again();
}

void test_cost() {
    constexpr unsigned kMost = ui::kWide ? 240'000 : 110'000;
    ssb_again();
    finger(true, kWord, 1);
    const unsigned opening = largest_picture(300);
    finger(false, kWord, 500);
    finger(true, kClose, 1);
    const unsigned closing = largest_picture(300);
    finger(false, kClose, 500);
    std::printf("F-KEYS: opening draws %u pixels, closing %u\n", opening, closing);
    check(opening <= kMost && closing <= kMost, "opening or closing draws too much");

    const auto round = [] {
        open_macros();
        touch(key_at(0));
        run_with_messages(500);
        take_asked();
    };
    for (int i = 0; i < 3; i++) round();
    const size_t before = heap_used();
    for (int i = 0; i < 50; i++) round();
    const long grown = static_cast<long>(heap_used()) - static_cast<long>(before);
    check(grown <= 1024, "50 macros take " + std::to_string(grown) + " bytes");
    take_sent();
}

}  // namespace

int main() {
    start_receiving();
    test_where_it_exists();
    test_each_key();
    test_a_finger_that_slides();
    test_refused();
    test_a_macro_that_changes_under_the_finger();
    test_a_change_that_cannot_be_seen();
    test_a_change_just_before_the_finger_is_lifted();
    test_announced_changes();
    test_a_macro_changed_at_a_pc();
    test_late_answers();
    test_no_answers();
    test_one_answer_is_lost();
    test_all_macros_are_asked_when_the_link_returns();
    test_cost();
    return result();
}
