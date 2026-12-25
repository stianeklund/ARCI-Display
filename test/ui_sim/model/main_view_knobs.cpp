// Knobs of the console that change the receive filter: the ruler that shows them, what is no knob, and a finger on that
// ruler.
#include "model/main_view_filter_bench.h"

namespace {

void test_knobs() {
    turn(radio_sl_filter_subject, 3);
    check_picture("Turn_low_cut", "a knob for the low cut");
    check(take_sent().empty(), "a knob makes the display send something");
    run_with_messages(1700);
    check(large_filter_open(), "it stays for 2 s");
    run_with_messages(400);
    check_picture("SSB_receive", "and goes away");

    event(Kind::Tx);
    event(Kind::MainMeter, 24);
    event(Kind::Swr, 4);
    event(Kind::Alc, 15);
    run_with_messages(400);
    turn(radio_sh_filter_subject, 9);
    check_picture("Turn_high_cut_on_transmit", "a knob for the high cut on the air");
    event(Kind::Rx);
    event(Kind::MainMeter, 21);
    ssb_again();

    in_cw();
    turn(radio_cw_bandwidth_subject, 500);
    check_picture("Turn_CW_width", "a knob for the width");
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
    check_picture("Turn_notch", "the notch that ARCI announces");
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
    check_picture("Choose_AGC", "a knob with another strip open is a text at the top", "", [](TopPanelData &top, LargeFilterData &) {
        static constexpr ui::TurnedValue kText = {.label = "LOW CUT", .short_label = "LO CUT", .text = "200 Hz", .track = ui::TurnedValue::Track::None};
        top.turned = &kText;
    });
    touch(kClose);
    check_picture("SSB_receive", "CLOSE takes the value with it");
    run_with_messages(500);

    open_filter();
    turn(radio_sl_filter_subject, 3);
    check_picture("Filter_by_touch", "a knob in the open filter marks its edge", "", filter_is(200, 2800, "2.6k", FilterHandle::LowCut));
    run_with_messages(2200);
    check_picture("Filter_by_touch", "the open filter stays");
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
    check_picture("Turn_NR_level", "a value that ARCI announces later is shown in its place");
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

void test_with_one_large_meter() {
    set(radio_meters_at_top_subject, static_cast<int>(ui::MetersAtTop::OneLarge));
    run_with_messages(200);
    turn(radio_sl_filter_subject, 3);
    check_picture("Large_Turn_low_cut", "a knob beside the large meter is a text");
    run_with_messages(2200);
    check_picture("Large_SSB_receive", "it goes away");
    set(radio_notch_subject, 2);
    set(radio_notch_freq_subject, 40);
    run_with_messages(1500);
    console("UINF040;");
    check_picture("Large_Set_notch", "the notch beside the large meter");
    console("UIMN0;");
    ssb_again();
    open_filter();
    check_picture("Large_Filter_by_touch", "the filter opened by touch");
    turn(radio_sl_filter_subject, 3);
    check_picture("Large_Filter_by_touch", "a knob marks the edge", "", filter_is(200, 2800, "2.6k", FilterHandle::LowCut));
    close_strip();
    set(radio_meters_at_top_subject, static_cast<int>(ui::MetersAtTop::Three));
    ssb_again();
    check_picture("SSB_receive", "three meters again");
}

}  // namespace

int main() {
    start_receiving();

    test_knobs();
    test_no_knob();
    test_a_knob_with_an_open_strip();
    test_other_values_take_its_place();
    test_the_settings_take_it_away();
    test_a_finger_on_the_ruler_of_a_knob();
    test_a_long_touch_keeps_it_open();
    test_what_ends_a_finger_on_it();
    test_the_radio_goes_off();
    test_a_gain_over_the_notch();
    test_the_rows_behind_it_wait();
    test_the_strip_of_the_notch_leaves_no_ruler();
    test_with_one_large_meter();
    return result();
}
