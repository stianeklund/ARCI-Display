// Knobs of the console that change the receive filter: the ruler that shows them, what is no knob, and a finger on that
// ruler.
#include "model/main_view_filter_bench.h"

namespace {

// check_picture() with the meters as they are arranged now
void check_state(const char *state, const std::string &what, const char *message = "", const Change &change = {}) {
    check_picture(((large_meter() ? "Large_" : "") + std::string(state)).c_str(), what, message, change);
}

void arrange(ui::MetersAtTop meters) {
    set(radio_meters_at_top_subject, static_cast<int>(meters));
    run_with_messages(200);
}

void go_on_air() {
    event(Kind::Tx);
    event(Kind::MainMeter, 24);
    event(Kind::Swr, 4);
    event(Kind::Alc, 15);
    run_with_messages(400);
}
void go_off_air() {
    event(Kind::Rx);
    event(Kind::MainMeter, 21);
}

void test_knobs() {
    turn(radio_sl_filter_subject, 3);
    check_state("Turn_low_cut", "a knob for the low cut");
    check(take_sent().empty(), "a knob makes the display send something");
    run_with_messages(1700);
    check(large_filter_open(), "it stays for 2 s");
    run_with_messages(400);
    check_state("SSB_receive", "and goes away");

    go_on_air();
    turn(radio_sh_filter_subject, 9);
    check_state("Turn_high_cut_on_transmit", "a knob for the high cut on the air");
    go_off_air();
    ssb_again();

    in_cw();
    turn(radio_cw_bandwidth_subject, 500);
    check_state("Turn_CW_width", "a knob for the width");
    run_with_messages(2200);
    console("UIIS0750;");
    check(lv_subject_get_int(&radio_cw_shift_hz_subject) == 750 && large_filter_open(), "the shift that ARCI announces");
    console("UIMN0;");
    check(!large_filter_open(), "ARCI closes the shift");
    out_of_cw();

    set(radio_notch_subject, 2);
    set(radio_notch_freq_subject, 20);
    run_with_messages(1500);
    take_sent();
    console("UINF040;");
    check_state("Turn_notch", "the notch that ARCI announces");
    console("UIMN0;");
    check(!large_filter_open(), "ARCI closes the notch");
    ssb_again();
}

// The answers to a change of mode, filter or band are no knob
void test_no_knob() {
    const auto quiet = [](const char *what) {
        for (int i = 0; i < 12; i++) {
            run_with_messages(100);
            check(!large_filter_open(), std::string(what) + " looks like a knob");
        }
    };
    in_cw();
    kenwood_if_data_t data = {};
    data.mode = 2;
    post(radio_if_data_subject, data);
    run_with_messages(200);
    set(radio_sh_filter_subject, 5);
    run_with_messages(100);
    set(radio_sl_filter_subject, 1);
    quiet("another mode");
    set(radio_filter_subject, 2);
    set(radio_sh_filter_subject, 7);
    quiet("filter B");
    frequencies(21'200'000, 14'200'000);
    set(radio_sl_filter_subject, 5);
    quiet("another band");
    const auto receive_on = [](radio::Vfo vfo, int channel) {
        post(radio_vfo_consolidated_subject,
             radio::VfoState{.a_hz = 14'195'000, .b_hz = 14'200'000, .memory_hz = 14'210'000, .receive = vfo, .transmit = vfo,
                             .split_known = true, .memory_channel = channel});
    };
    receive_on(radio::Vfo::A, -1);
    run_with_messages(1500);
    receive_on(radio::Vfo::B, -1);
    set(radio_sl_filter_subject, 4);
    quiet("VFO B on the same band");
    for (const int channel : {12, 13}) {
        receive_on(radio::Vfo::Memory, channel);
        set(radio_sl_filter_subject, channel - 10);
        quiet("another memory channel");
    }
    out_of_cw();

    s_asking = true;
    turn(radio_sl_filter_subject, 3);
    quiet("an answer to the questions of the start");
    s_asking = false;
    set(radio_sl_filter_subject, -1);
    run_with_messages(1500);
    turn(radio_sh_filter_subject, 9);
    quiet("half a filter");
    ssb_again();

    // The shift that ARCI announced in CW has no place in SSB
    in_cw();
    console("UIIS0750;");
    check(large_filter_open(), "the shift in CW");
    set(radio_mode_subject, 2);
    quiet("the shift of CW in SSB");
    out_of_cw();

    // Our own change, answered late
    open_filter();
    const Place low("Filter_by_touch", FilterHandle::LowCut);
    finger(true, {low.x, kRulerY}, 50);
    slide(low.x, low.x + 100 * low.per_hz, 200);
    finger(false, {low.x + 100 * low.per_hz, kRulerY}, 200);
    run_with_messages(350);
    touch(kClose);
    set(radio_sl_filter_subject, 4);
    quiet("the answer to a finger");
    ssb_again();
    close_strip();
}

void test_a_knob_with_an_open_strip() {
    tap(BottomKey::Agc);
    run_with_messages(500);
    turn(radio_sl_filter_subject, 3);
    check_state("Choose_AGC_turn_low_cut", "a knob with another strip open is a text at the top");
    go_on_air();
    turn(radio_sl_filter_subject, 3);
    check_state("Choose_AGC_on_transmit_turn_low_cut", "the same on the air");
    go_off_air();
    run_with_messages(2500);
    turn(radio_sl_filter_subject, 3);
    touch(kClose);
    check_state("SSB_receive", "CLOSE takes the value with it");
    run_with_messages(500);

    open_filter();
    turn(radio_sl_filter_subject, 3);
    check_state("Filter_by_touch", "a knob in the open filter marks its edge", "", filter_is(200, 2800, "2.6k", FilterHandle::LowCut));
    run_with_messages(2200);
    check_state("Filter_by_touch", "the open filter stays");
    close_strip();

    // A strip that is opened over a knob
    turn(radio_sl_filter_subject, 3);
    run_with_messages(100);
    check(large_filter_open(), "a knob opens the ruler");
    tap(FunctionKey::NoiseBlanker);
    check(strip_open() && !large_filter_open(), "a strip takes the place of the ruler");
    run_with_messages(500);
    close_strip();
    ssb_again();
}

void test_other_values_take_its_place() {
    turn(radio_sl_filter_subject, 3);
    run_with_messages(100);
    console("UIRL005;");
    check_state("Turn_NR_level", "a value that ARCI announces later is shown in its place");
    turn(radio_sh_filter_subject, 9);
    run_with_messages(100);
    check(large_filter_open(), "and the filter in place of that one");
    console("UIMN0;");
    ssb_again();
}

void test_the_settings_take_it_away() {
    set(radio_notch_subject, 2);
    set(radio_notch_freq_subject, 20);
    run_with_messages(1500);
    console("UINF040;");
    check(large_filter_open(), "the ruler is open before the settings");
    take_sent();
    tap_gear();
    run_with_messages(100);
    check(std::exchange(s_settings_opened, 0) == 1 && take_sent() == "UIMN0;" && !large_filter_open(), "the settings close the notch");
    ssb_again();
    turn(radio_sl_filter_subject, 3);
    tap_gear();
    run_with_messages(100);
    check(std::exchange(s_settings_opened, 0) == 1 && !large_filter_open(), "the settings close the ruler of a knob");
    ssb_again();
}

// The finger can take a handle of the ruler that a knob has opened
void test_a_finger_on_the_ruler_of_a_knob() {
    turn(radio_sl_filter_subject, 3);
    run_with_messages(600);
    const Place high("Turn_low_cut", FilterHandle::HighCut);
    take_sent();
    finger(true, {high.x, kRulerY}, 50);
    slide(high.x, high.x - 200 * high.per_hz, 400);
    finger(false, {high.x - 200 * high.per_hz, kRulerY}, 200);
    const std::string sent = take_sent();
    check(sent.find("SH08;") != std::string::npos, "the ruler of a knob sends " + sent);
    run_with_messages(3500);
    check(large_filter_open(), "a finger keeps it open for 5 s");
    run_with_messages(2000);
    check(!large_filter_open(), "then it goes away");
    ssb_again();
}

// The console and the setting do not take the handle out of the finger
void test_changes_under_a_finger() {
    turn(radio_sl_filter_subject, 3);
    run_with_messages(600);
    const Place high("Turn_low_cut", FilterHandle::HighCut);
    const ui::MetersAtTop now = large_meter() ? ui::MetersAtTop::OneLarge : ui::MetersAtTop::Three;
    const ui::MetersAtTop other = large_meter() ? ui::MetersAtTop::Three : ui::MetersAtTop::OneLarge;
    finger(true, {high.x, kRulerY}, 50);
    slide(high.x, high.x - 100 * high.per_hz, 200);
    turn(radio_sl_filter_subject, 4);
    arrange(other);
    check(large_filter_open(), "the ruler goes away under a finger that pulls");
    take_sent();
    slide(high.x - 100 * high.per_hz, high.x - 200 * high.per_hz, 400);
    finger(false, {high.x - 200 * high.per_hz, kRulerY}, 200);
    const std::string sent = take_sent();
    check(sent.find("SH08;") != std::string::npos && sent.find("SL") == std::string::npos, "the pull goes on and sends " + sent);
    arrange(now);
    run_with_messages(5200);
    check(!large_filter_open(), "it goes away after that pull");
    ssb_again();
}

// It lies still on a handle
void test_a_long_touch_keeps_it_open() {
    turn(radio_sl_filter_subject, 3);
    run_with_messages(600);
    const Place high("Turn_low_cut", FilterHandle::HighCut);
    take_sent();
    finger(true, {high.x, kRulerY}, 50);
    run_with_messages(7000);
    check(large_filter_open() && take_sent().empty(), "the ruler goes away under a finger");
    finger(false, {high.x, kRulerY}, 50);
    run_with_messages(5200);
    check(!large_filter_open(), "it goes away after that finger");
    ssb_again();
}

void test_what_ends_a_finger_on_it() {
    const int idle = running_timers();
    const Place high("Turn_low_cut", FilterHandle::HighCut);
    const auto pull_a_little = [&] {
        turn(radio_sl_filter_subject, 3);
        run_with_messages(600);
        finger(true, {high.x, kRulerY}, 50);
        slide(high.x, high.x - 10, 100);
        take_sent();
    };

    // LVGL forgets a finger that wakes the display, without the end of the touch
    pull_a_little();
    screensaver_request_backlight(0);
    finger(true, {high.x - 10, kRulerY}, 200);
    finger(false, {high.x - 10, kRulerY}, 200);
    screensaver_request_wake();
    run_with_messages(6000);
    check(!large_filter_open(), "the ruler stays after the display was dark");
    check(running_timers() == idle, "a timer goes on after the display was dark");
    take_sent();
    tap(BottomKey::Mode);
    run_with_messages(100);
    check(strip_open() && take_sent().empty(), "a touch on MODE does not open MODE after the display was dark");
    close_strip();
    ssb_again();

    pull_a_little();
    set(radio_lock_subject, 1);
    run_with_messages(100);
    take_sent();
    slide(high.x - 10, high.x - 80, 300);
    finger(false, {high.x - 80, kRulerY}, 500);
    const std::string sent = take_sent();
    check(sent.find("SH0") == std::string::npos, "LOCK does not end a pull: " + sent);
    turn(radio_sl_filter_subject, 3);
    run_with_messages(600);
    s_redrawn = s_redrawn_below = 0;
    finger(true, {high.x, kRulerY}, 50);
    slide(high.x, high.x - 80, 300);
    finger(false, {high.x - 80, kRulerY}, 50);
    check(take_sent().empty(), "a handle can be pulled while locked");
    check(s_redrawn > 0 && s_redrawn_below == 0, "a locked handle does not say why");
    set(radio_lock_subject, 0);
    ssb_again();
}

void test_the_radio_goes_off() {
    set(radio_notch_subject, 2);
    set(radio_notch_freq_subject, 20);
    run_with_messages(1500);
    console("UINF040;");
    check(large_filter_open(), "the notch of ARCI");
    radio_off();
    check(!large_filter_open(), "the ruler stays when the radio is off");
    radio_on();
    ssb_again();

    // Shown for 5 s after a finger, and the radio is back before that
    const Place high("Turn_low_cut", FilterHandle::HighCut);
    turn(radio_sl_filter_subject, 3);
    run_with_messages(600);
    finger(true, {high.x, kRulerY}, 50);
    finger(false, {high.x, kRulerY}, 50);
    radio_off();
    radio_on();
    check(!large_filter_open(), "the ruler comes back with the radio");
    ssb_again();
}

// ARCI does not send its value again, and the notch can have moved since
void test_a_gain_over_the_notch() {
    set(radio_notch_subject, 2);
    set(radio_notch_freq_subject, 20);
    run_with_messages(1500);
    console("UINF040;");
    set(radio_notch_freq_subject, 45);
    run_with_messages(100);
    set(radio_af_gain_subject, 100);
    run_with_messages(2500);
    check(radio_model().turned_value() && radio_model().turned_value()->control == radio::Control::Notch, "the notch is still open");
    check(lv_subject_get_int(&radio_notch_freq_subject) == 45, "an old value of ARCI replaces the notch");
    console("UIMN0;");
    ssb_again();
}

// Nobody sees the rows then
void test_the_rows_behind_it_wait() {
    turn(radio_sl_filter_subject, 3);
    run_with_messages(200);
    s_bottom_fills = 0;
    set(radio_agc_subject, 2);
    set(radio_rit_status_subject, 1);
    run_with_messages(500);
    check(large_filter_open() && s_bottom_fills == 0, "the bottom row is filled behind the ruler");
    run_with_messages(2000);
    check(!large_filter_open() && s_bottom_fills > 0, "the bottom row is not filled afterwards");
    set(radio_rit_status_subject, 0);
    ssb_again();
}

// ARCI still has the notch open when its strip closes
void test_the_strip_of_the_notch_leaves_no_ruler() {
    set(radio_notch_subject, 2);
    set(radio_notch_freq_subject, 40);
    run_with_messages(1500);
    open_notch();
    console("UINF040;");
    finger(true, kClose, 40);
    finger(false, kClose, 1);
    for (int ms = 0; ms < 500; ms++) {
        sim_run(1);
        if (large_filter_open()) return check(false, "a ruler flashes when the strip of the notch closes");
    }
    ssb_again();
}

// With the same picture of it on the air
void test_a_transmission_while_it_is_open() {
    turn(radio_sh_filter_subject, 9);
    run_with_messages(300);
    go_on_air();
    check_state("Turn_high_cut_on_transmit", "the ruler stays when a transmission starts");
    go_off_air();
    run_with_messages(2500);
    check_state("SSB_receive", "and goes away after it");

    go_on_air();
    turn(radio_sl_filter_subject, 3);
    go_off_air();
    run_with_messages(1000);
    check_state("Turn_low_cut", "the ruler stays when a transmission ends");
    ssb_again();
}

void test_the_link_is_lost() {
    set(radio_notch_subject, 2);
    set(radio_notch_freq_subject, 20);
    run_with_messages(1500);
    console("UINF040;");
    check(large_filter_open(), "the notch of ARCI before the link is lost");
    s_arci_answers = false;
    s_message = false;
    sim_run(40'000);
    check(radio_state() == ui::RadioState::NoLink && !large_filter_open(), "the ruler stays without a link");
    turn(radio_sl_filter_subject, 3);
    check(!large_filter_open(), "a value opens the ruler without a link");
    s_arci_answers = true;
    s_power = CatPowerReport::On;
    event(Kind::MainMeter, 21);
    run_with_messages(15'000);  // Everything is asked again. The answers are no knob
    check(!large_filter_open(), "the ruler opens by itself when the link is back");
    console("UIMN0;");
    ssb_again();
    check_state("SSB_receive", "the link is back");
}

void test_other_meters_while_it_is_open() {
    const bool large = large_meter();
    const ui::MetersAtTop now = large ? ui::MetersAtTop::OneLarge : ui::MetersAtTop::Three;
    const ui::MetersAtTop other = large ? ui::MetersAtTop::Three : ui::MetersAtTop::OneLarge;
    turn(radio_sl_filter_subject, 3);
    run_with_messages(200);
    arrange(other);
    check_state("Turn_low_cut", "the ruler stays with the other meters");
    arrange(now);
    check_state("Turn_low_cut", "and with the first ones again");
    run_with_messages(2200);
    check_state("SSB_receive", "it goes away as always");

    open_filter();
    arrange(other);
    check_state("Filter_by_touch", "the opened filter stays with the other meters");
    arrange(now);
    close_strip();
    ssb_again();
}

}  // namespace

int main() {
    start_receiving();

    for (const ui::MetersAtTop meters : {ui::MetersAtTop::Three, ui::MetersAtTop::OneLarge}) {
        std::printf("%s\n", meters == ui::MetersAtTop::Three ? "Three meters" : "One large meter");
        arrange(meters);
        ssb_again();
        test_knobs();
        test_no_knob();
        test_a_knob_with_an_open_strip();
        test_other_values_take_its_place();
        test_the_settings_take_it_away();
        test_a_finger_on_the_ruler_of_a_knob();
        test_changes_under_a_finger();
        test_a_long_touch_keeps_it_open();
        test_what_ends_a_finger_on_it();
        test_the_radio_goes_off();
        test_a_gain_over_the_notch();
        test_the_rows_behind_it_wait();
        test_the_strip_of_the_notch_leaves_no_ruler();
        test_a_transmission_while_it_is_open();
        test_the_link_is_lost();
        test_other_meters_while_it_is_open();
    }
    arrange(ui::MetersAtTop::Three);
    check_state("SSB_receive", "three meters again");
    return result();
}
