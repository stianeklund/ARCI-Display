// The SHIFT/WIDTH knob of ARCI in the strips: where it goes, what it sends, and that nothing which transmits or changes
// the band, the mode or the antenna happens without a push.
#include "model/main_view_bench.h"

namespace {

using KnobKind = radio::KnobEvent::Kind;
constexpr int kExtra = ui::StripData::kExtra;

bool is_open() { return !lv_obj_is_hidden(lv_obj_get_child(s_screen, -3)); }

void knob(KnobKind kind, int clicks = 0, uint32_t then_ms = 200) {
    s_knob.push_back({kind, static_cast<int8_t>(clicks), lv_tick_get()});
    run_with_messages(then_ms);
}
void width(int clicks) { knob(KnobKind::Width, clicks, 300); }  // Longer than the rest
void push() { knob(KnobKind::Push); }
void hold() { knob(KnobKind::Hold); }

template <typename Key>
void open(Key key) {
    tap(key);
    run_with_messages(500);
    check(is_open(), "the strip opens");
    take_sent();
}

void close() {
    if (is_open()) tap(kClose.x, kClose.y);
    run_with_messages(500);
    ssb_again();
    s_knob_told.clear();
}

void console(const char *message) {
    s_console = radio::parse_console_message(message);
    run_with_messages(100);
}

void expect_sent(const std::string &wanted, const std::string &what) {
    const std::string sent = take_sent();
    check(sent == wanted, what + " sends " + sent + ", not " + wanted);
}

MainScreenState with_mark(const char *state, int option) {
    MainScreenState result = main_screen_state(state);
    (option == kExtra ? result.strip.extra : result.strip.options[option]).marked = true;
    return result;
}
void check_marked(const char *state, int option, const std::string &what) {
    check_picture(state, what, "", [&](MainScreenState &data) { data.strip = with_mark(state, option).strip; });
}

// ---- What ARCI hears

void test_arci_knows_that_a_strip_is_open() {
    s_knob_told.clear();
    open(FunctionKey::NoiseReduction);
    check(s_knob_told == "UISN2;", "opening tells " + s_knob_told);
    run_with_messages(4200);
    check(s_knob_told == "UISN2;UISN2;UISN2;", "it is told again and again: " + s_knob_told);
    s_knob_told.clear();
    tap(kClose.x, kClose.y);
    run_with_messages(5000);
    check(s_knob_told == "UISN0;", "CLOSE tells " + s_knob_told);

    s_knob_told.clear();
    open(BottomKey::Band);
    event(Kind::Tx);
    run_with_messages(300);
    check(!is_open() && s_knob_told == "UISN2;UISN0;", "a strip that closes by itself tells " + s_knob_told);
    event(Kind::Rx);
    event(Kind::MainMeter, 21);
    close();

    // There the knob is the filter, which the strip shows
    tap_filter();
    run_with_messages(3000);
    check(is_open() && s_knob_told.empty(), "FILTER takes the knob: " + s_knob_told);
    close();

    // From after the strip closed
    s_knob.push_back({KnobKind::Push, 0, lv_tick_get()});
    open(FunctionKey::NoiseReduction);
    check(is_open() && s_knob.empty(), "an old push closes the next strip");
    close();
}

// ---- NR, NB, NOTCH and AGC

void test_turning_switches_noise_reduction() {
    open(FunctionKey::NoiseReduction);  // At NR1
    console("UIRL005;");
    width(1);
    expect_sent("NR2;NR;UIRS;", "one click from NR1");
    console("UIRS004;");
    width(1);
    expect_sent("NR0;NR;UIMN0;", "past the last option, with the level of NR2 open,");
    check(is_open(), "OFF closes the strip");
    console("UIMN0;");
    knob(KnobKind::Shift, 1);
    expect_sent("", "SHIFT without a level");
    width(-1);
    expect_sent("NR2;NR;UIRS;", "to the left of OFF");
    width(-1);
    expect_sent("NR1;NR;UIRL;", "to the left of NR2");
    console("UIRL005;");
    check_picture("Choose_NR", "the option that was turned to is the chosen one");
    take_sent();
    push();
    expect_sent("UIMN0;", "a push");
    check(!is_open(), "a push leaves the strip open");
    close();
}

void test_only_the_last_one_is_sent() {
    open(FunctionKey::NoiseBlanker);  // At NB1
    for (int i = 0; i < 2; i++) knob(KnobKind::Width, 1, 100);
    expect_sent("", "turning");
    run_with_messages(300);
    expect_sent("NB3;NB;UINL;", "two clicks, one after the other,");
    knob(KnobKind::Width, 1, 0);
    knob(KnobKind::Width, -1);
    run_with_messages(300);
    expect_sent("", "there and back");
    knob(KnobKind::Width, 1, 0);
    push();
    const std::string sent = take_sent();
    check(sent.starts_with("NB0;NB;") && !is_open(), "a push right after a click loses it: " + sent);
    close();
    open(FunctionKey::NoiseBlanker);
    knob(KnobKind::Width, 1, 0);
    hold();
    expect_sent("", "a hold right after a click");
    check(!is_open(), "a hold leaves the strip open");
    close();
}

void test_notch_and_agc() {
    open(FunctionKey::Notch);
    width(1);
    expect_sent("NT10;NT;", "AUTO");
    width(1);
    expect_sent("NT20;NT;BP;UINF;BP;", "MAN");
    width(1);
    expect_sent("NT21;NT;BP;UINF;BP;", "WIDE");
    width(1);
    expect_sent("NT00;NT;", "OFF after WIDE");
    check(is_open(), "the strip of the notch closes");
    close();

    set(radio_mode_subject, 3);
    run_with_messages(500);
    open(FunctionKey::Notch);
    width(1);
    expect_sent("NT20;NT;BP;UINF;BP;", "CW has no AUTO: one click from OFF");
    close();

    open(BottomKey::Agc);
    width(-1);
    expect_sent("GC0;GC;", "to the left of SLOW");
    width(1);
    expect_sent("GC1;GC;", "and back");
    check(is_open(), "the strip of the AGC closes");
    close();
}

// ARCI closes a level that is not turned, and sends SHIFT here then
void test_shift_opens_the_level_again() {
    open(FunctionKey::NoiseReduction);
    console("UIRL005;");
    console("UIMN0;");
    take_sent();
    knob(KnobKind::Shift, 1);
    expect_sent("UIRL;", "SHIFT without an open level");
    close();
    open(BottomKey::Mode);
    knob(KnobKind::Shift, 1);
    expect_sent("", "SHIFT in MODE");
    close();
}

// ---- What needs a push

void test_mode_needs_a_push() {
    open(BottomKey::Mode);  // At USB
    width(1);
    run_with_messages(1000);
    expect_sent("", "turning in MODE");
    check_marked("Choose_mode", 2, "the bar is at CW");
    width(-1);
    check_marked("Choose_mode", 1, "the bar on the chosen option");
    width(-2);
    check_marked("Choose_mode", kExtra, "DATA is the last one");
    push();
    check(take_sent().starts_with("DA1;DA;") && is_open(), "DATA by a push");
    width(2);
    push();
    check(take_sent().starts_with("MD2;MD;") && !is_open(), "a push takes the option with the bar and closes");
    close();
    open(BottomKey::Mode);
    push();
    expect_sent("", "a push without a click before");
    check(!is_open(), "it does not close");
    close();
}

void test_a_touch_takes_the_bar_away() {
    open(BottomKey::Mode);
    width(1);
    tap(ui::kWidth - 180, 425);  // DATA
    check(take_sent().starts_with("DA1;"), "DATA by touch");
    push();
    expect_sent("", "a push after a touch");
    close();
}

void test_tune_and_band() {
    open(FunctionKey::Tuner);  // IN
    width(1);
    run_with_messages(2000);
    expect_sent("", "the bar on TUNE");
    check_marked("Choose_tuner", 2, "the bar is at TUNE");
    hold();
    expect_sent("", "a hold on TUNE");
    open(FunctionKey::Tuner);
    width(1);
    s_tunes_wanted++;
    push();
    check(take_sent().find("AC111;") != std::string::npos && !is_open(), "a push starts the tuner");
    close();

    open(BottomKey::Band);  // 20 m
    width(1);
    push();
    check(take_sent().starts_with("BU05;"), "17 m");
    close();
    open(BottomKey::Band);
    width(-6);
    push();  // TYPE, then the keys
    run_with_messages(500);
    check(is_open(), "TYPE opens the keys");
    s_knob_told.clear();
    run_with_messages(2200);
    check(s_knob_told.starts_with("UISN2;"), "the knob is still told to be here");
    width(1);
    push();
    push();
    width(-1);
    push();  // SET, before the first one
    expect_sent("FA00011000000;FA;", "11 and SET");
    close();
}

void test_antennas_that_are_there() {
    choose(radio_antenna_touch_subject, ui::AntennaTouch::TouchKey);
    ssb_again();
    open(BottomKey::Antenna);  // 1. Not there: 4 and 6
    s_switch_asked = 0;
    width(3);
    run_with_messages(1000);
    check(s_switch_asked == 0, "turning asks for an antenna");
    push();
    check(s_switch_asked == 5, "three clicks from 1 come to " + std::to_string(s_switch_asked));
    close();
    choose(radio_antenna_touch_subject, ui::AntennaTouch::ShowOnly);
    ssb_again();
}

void test_a_macro_needs_a_push() {
    const auto tap_macros = [] { tap(ui::top_layout::half::kGearX - 60, 27); };
    choose(radio_meters_at_top_subject, ui::MetersAtTop::OneLarge);
    choose(radio_key_names_shown_subject, ui::KeyNamesShown::TouchKey);
    run_with_messages(500);
    tap_macros();
    run_with_messages(500);
    check(is_open(), "the strip of the macros opens");
    take_sent();
    width(1);
    run_with_messages(1000);
    expect_sent("", "turning over the macros");
    push();
    expect_sent("MXE1;", "a push on the first one");
    run_with_messages(500);
    tap_macros();
    run_with_messages(500);
    take_sent();
    width(-1);
    push();  // F6 has none
    expect_sent("MXE5;", "to the left comes the last key with a macro");
    close();
    choose(radio_meters_at_top_subject, ui::MetersAtTop::Three);
    choose(radio_key_names_shown_subject, ui::KeyNamesShown::Press);
    ssb_again();
}

void test_the_radio_does_not_hear_it() {
    open(FunctionKey::NoiseReduction);
    s_can_send = false;
    width(1);
    s_can_send = true;
    run_with_messages(500);
    expect_sent("", "what could not be sent");
    check(is_open() && lv_subject_get_int(&radio_nr_subject) == 1, "NR2 is shown although it was not sent");
    close();
}

}  // namespace

int main() {
    start_receiving();
    test_arci_knows_that_a_strip_is_open();
    test_turning_switches_noise_reduction();
    test_only_the_last_one_is_sent();
    test_notch_and_agc();
    test_shift_opens_the_level_again();
    test_mode_needs_a_push();
    test_a_touch_takes_the_bar_away();
    test_tune_and_band();
    test_antennas_that_are_there();
    test_a_macro_needs_a_push();
    test_the_radio_does_not_hear_it();
    return result();
}
