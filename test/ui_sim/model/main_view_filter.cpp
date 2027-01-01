// The receive filter on the main screen: fingers on the large one, what ends a pull, and what is drawn.
#include "model/main_view_filter_bench.h"

#include <functional>
#include <vector>

namespace {

// ---- Fingers

void test_a_drag() {
    open_filter();
    const Place low("Filter_by_touch", FilterHandle::LowCut);
    finger(true, {low.x, kRulerY}, 100);
    check(take_sent().empty(), "a touch alone sends something");
    slide(low.x, low.x + 300 * low.per_hz, 1000);
    finger(true, {low.x + 300 * low.per_hz, kRulerY}, 100);
    const int value = lv_subject_get_int(&radio_sl_filter_subject);
    check(value == 3, "the finger changes the values of the radio itself");
    std::vector<std::string> sent = split_up(take_sent());
    check(!sent.empty() && sent.size() <= 12, std::to_string(sent.size()) + " messages in a drag of 1 s");
    for (const std::string &one : sent) check(one.starts_with("SL") && one.size() == 5, "a drag of the low cut sends " + one);
    check(sent.back() == "SL06;", "the last value of the drag is " + sent.back());  // 500 Hz
    check_picture("Filter_by_touch", "all show the value under the finger", "", filter_is(500, 2800, "2.3k", FilterHandle::LowCut));

    // The radio reports in between: the finger wins, and the other edge is that of the radio
    set(radio_sl_filter_subject, 5);
    set(radio_sh_filter_subject, 8);
    check_picture("Filter_by_touch", "the radio under the finger", "", filter_is(500, 2600, "2.1k", FilterHandle::LowCut));
    finger(false, {low.x + 300 * low.per_hz, kRulerY}, 100);
    run_with_messages(400);
    check(take_sent().ends_with("SL;"), "the radio is asked after the last change");
    set(radio_sl_filter_subject, 5);
    run_with_messages(1200);
    check_picture("Filter_by_touch", "then the radio wins", "", filter_is(400, 2600, "2.2k", FilterHandle::LowCut));
    run_with_messages(5000);
    check_picture("Filter_by_touch", "the mark goes away", "", filter_is(400, 2600, "2.2k", FilterHandle::None));
    take_sent();
    s_redrawn = 0;
    run_with_messages(2000);
    check(s_redrawn == 0 && take_sent().empty(), "nothing goes on afterwards");
    close_strip();
    ssb_again();
    check_picture("SSB_receive", "closed after a drag");
}

void test_the_last_value_of_a_fast_drag() {
    for (const uint32_t ms : {20, 60, 140, 300}) {
        open_filter();
        const Place high("Filter_by_touch", FilterHandle::HighCut);
        finger(true, {high.x, kRulerY}, 30);
        slide(high.x, high.x - 400 * high.per_hz, ms);
        finger(true, {high.x - 400 * high.per_hz, kRulerY}, 40);  // LVGL reads the panel every 33 ms
        finger(false, {high.x - 400 * high.per_hz, kRulerY}, 30);
        run_with_messages(200);
        std::vector<std::string> sent = split_up(take_sent());
        if (!sent.empty() && sent.back() == "SH;") sent.pop_back();  // The question afterwards
        check(!sent.empty() && sent.back() == "SH07;", "a drag of " + std::to_string(ms) + " ms ends with " + (sent.empty() ? "nothing" : sent.back()));
        run_with_messages(1500);
        close_strip();
        ssb_again();
    }
}

void test_what_ends_a_drag() {
    struct Case {
        const char *name;
        std::function<void()> happens, back;
        bool closes;
    };
    const std::vector<Case> cases = {
        {"LOCK", [] { set(radio_lock_subject, 1); }, [] { set(radio_lock_subject, 0); }, true},
        {"dark", [] { screensaver_request_backlight(0); }, [] { screensaver_request_wake(); }, true},
        {"CW", [] { set(radio_mode_subject, 3); }, [] { set(radio_mode_subject, 2); }, false},
        {"DATA", [] { set(radio_data_mode_subject, 1); }, [] { set(radio_data_mode_subject, 0); }, false},
        {"filter B", [] { set(radio_filter_subject, 2); }, [] { set(radio_filter_subject, 1); }, false},
        {"radio off", radio_off, radio_on, true},
    };
    for (const Case &one : cases) {
        const std::string name = one.name;
        open_filter();
        const Place low("Filter_by_touch", FilterHandle::LowCut);
        finger(true, {low.x, kRulerY}, 50);
        slide(low.x, low.x + 100 * low.per_hz, 400);
        one.happens();
        run_with_messages(200);
        take_sent();
        slide(low.x + 100 * low.per_hz, low.x + 400 * low.per_hz, 400);
        finger(false, {low.x + 400 * low.per_hz, kRulerY}, 50);
        run_with_messages(500);
        const std::string sent = take_sent();
        check(sent.find("SL0") == std::string::npos && sent.find("SL1") == std::string::npos, name + " does not end the drag: " + sent);
        check(strip_open() != one.closes, name + (one.closes ? " leaves the filter open" : " closes the filter"));
        one.back();
        close_strip();
        ssb_again();
        check_picture("SSB_receive", "after " + name + " under the finger");
    }

    // On the air a filter may be changed
    event(Kind::Tx);
    run_with_messages(100);
    open_filter();
    const Place low("Filter_by_touch", FilterHandle::LowCut);
    finger(true, {low.x, kRulerY}, 50);
    slide(low.x, low.x + 100 * low.per_hz, 200);
    finger(false, {low.x + 100 * low.per_hz, kRulerY}, 200);
    check(take_sent().starts_with("SL04;"), "the filter can be changed on the air");
    event(Kind::Rx);
    event(Kind::MainMeter, 21);
    run_with_messages(1500);
    close_strip();
    ssb_again();
}

// The radio is locked just after a drag, before its last value is sent, which forgets that value. The large filter that a
// knob opened stays open then, and shows what the radio is asked for again at once
void test_lock_forgets_what_was_not_sent() {
    turn(radio_sl_filter_subject, 3);
    run_with_messages(300);
    check(large_filter_open() && !strip_open(), "a knob does not open the large filter");
    ui::LargeFilterData data = large_filter_state("Filter_by_touch");
    data.form = ui::LargeFilterData::Form::Knob;
    const LargeFilterLayout at = LargeFilterLayout::of(data);
    const float per_hz = (at.right - at.left) / static_cast<float>(at.ruler.to_hz - at.ruler.from_hz);
    float x = -1;
    for (const auto &zone : at.touch()) {
        if (zone.handle == FilterHandle::LowCut) x = (zone.left + zone.right) / 2;
    }
    take_sent();
    finger(true, {x, kRulerY}, 100);
    slide(x, x + 100 * per_hz, 400);
    check(take_sent().find("SL0") != std::string::npos, "the finger does not have the large filter of the knob");
    finger(true, {x + 100 * per_hz, kRulerY}, 300);
    take_sent();
    // One step on: its message is at once, and the next one waits 100 ms
    sim_touch(true, px(x + 300 * per_hz), px(kRulerY));
    std::string sent;
    for (int ms = 0; ms < 200 && sent.empty(); ms++) {
        sim_run(1);
        sent = take_sent();
    }
    finger(true, {x + 500 * per_hz, kRulerY}, 40);
    finger(false, {x + 500 * per_hz, kRulerY}, 40);
    const std::string early = take_sent();
    check(!sent.empty() && early.empty(), "the last value is not waiting");
    set(radio_lock_subject, 1);
    sim_run(100);
    check(large_filter_open(), "LOCK closes the large filter of a knob");
    lv_obj_invalidate(s_screen);
    sim_refresh_us();
    const auto left = picture();
    // The same values again fill it anew
    lv_subject_notify(&radio_filter_subject);
    sim_run(100);
    lv_obj_invalidate(s_screen);
    sim_refresh_us();
    check(left == picture(), "locked just after a drag, the large filter keeps what was not sent");
    set(radio_lock_subject, 0);
    ssb_again();
}

// The finger is ahead of what was sent
void test_what_was_not_sent_yet() {
    open_filter();
    const Place low("Filter_by_touch", FilterHandle::LowCut);
    finger(true, {low.x, kRulerY}, 50);
    slide(low.x, low.x + 100 * low.per_hz, 100);
    finger(true, {low.x + 100 * low.per_hz, kRulerY}, 300);
    check(take_sent() == "SL04;", "the first step is sent");
    s_can_send = false;
    slide(low.x + 100 * low.per_hz, low.x + 400 * low.per_hz, 100);
    set(radio_lock_subject, 1);
    s_can_send = true;
    run_with_messages(1000);
    const std::string sent = take_sent();
    check(sent == "SL;", "LOCK sends what the finger did before it: " + sent);
    finger(false, {low.x, kRulerY}, 50);
    set(radio_lock_subject, 0);
    ssb_again();

    open_filter();
    finger(true, {low.x, kRulerY}, 50);
    slide(low.x, low.x + 100 * low.per_hz, 200);
    run_with_messages(400);
    check(take_sent() == "SL04;", "the finger is still there");
    radio_off();
    finger(false, {low.x + 100 * low.per_hz, kRulerY}, 50);
    run_with_messages(1000);
    check(take_sent().find("SL") == std::string::npos, "a radio that is off is asked for the filter");
    radio_on();
    ssb_again();
}

// The notch of ARCI is the one it had before. MULTI would go on from there, so ARCI has to take the new one
void test_arci_takes_the_notch_of_a_finger() {
    set(radio_notch_subject, 2);
    set(radio_notch_freq_subject, 40);
    run_with_messages(1500);
    open_notch();
    console("UINF040;");
    take_sent();
    touch(kPlus);
    run_with_messages(600);
    const std::string sent = take_sent();
    check(sent == "BP041;BP;UIMN0;UINF;", "with the notch open in ARCI + sends " + sent);
    console("UINF041;");
    check(large_filter_open() && lv_subject_get_int(&radio_notch_freq_subject) == 41, "ARCI has the new place");
    console("UIPC080;");  // Another value is open there
    take_sent();
    touch(kPlus);
    run_with_messages(600);
    check(take_sent() == "BP042;BP;", "another value of ARCI is left alone");
    close_strip();
    ssb_again();
}

void test_the_mark_stays_with_another_knob() {
    open_filter();
    const Place low("Filter_by_touch", FilterHandle::LowCut);
    finger(true, {low.x, kRulerY}, 300);
    s_redrawn_below = 0;
    for (int i = 0; i < 40; i++) {  // At any moment between two pictures
        set(radio_af_gain_subject, 100 + i);
        s_message = true;
        sim_run(51);
    }
    check(s_redrawn_below == 0, "the mark flickers when the AF gain is turned");
    finger(false, {low.x, kRulerY}, 50);
    close_strip();
    ssb_again();
}

void test_width_and_shift_in_cw() {
    in_cw();
    open_filter();
    check_picture("Filter_by_touch_in_CW", "the filter in CW");
    const Place shift("Filter_by_touch_in_CW", FilterHandle::Shift);
    finger(true, {shift.x, kRulerY}, 50);
    slide(shift.x, shift.x + 100 * shift.per_hz, 400);
    finger(false, {shift.x + 100 * shift.per_hz, kRulerY}, 200);
    const std::string sent = take_sent();
    check(sent.find("IS 0800;") != std::string::npos, "the shift sends " + sent);
    run_with_messages(1500);
    close_strip();
    set(radio_cw_shift_hz_subject, 700);
    run_with_messages(100);
    const Place width("Filter_by_touch_in_CW", FilterHandle::Width);
    open_filter();
    finger(true, {width.x, kRulerY}, 50);
    slide(width.x, width.x + 100, 400);
    finger(false, {width.x + 100, kRulerY}, 200);
    const std::string wide = take_sent();
    check(wide.starts_with("FW0") && wide.find("IS") == std::string::npos, "the width sends " + wide);
    run_with_messages(1500);
    console("UIIS0750;");
    take_sent();
    touch(kClose);
    check(take_sent() == "UIMN0;", "CLOSE gives back the shift that is turned in the open filter");
    run_with_messages(500);
    out_of_cw();
}

void test_notch_by_touch() {
    open_notch();
    check_picture("Choose_notch", "the strip of the notch");
    touch(kManual);
    check(take_sent().starts_with("NT20;NT;BP;UINF;"), "MAN asks for the place");
    set(radio_notch_subject, 2);
    set(radio_notch_freq_subject, 40);
    check_picture("Set_notch_by_touch", "MAN shows the place without a word of ARCI");
    console("UINF040;");
    check_picture("Set_notch_by_touch", "the same with ARCI's value");
    run_with_messages(500);
    take_sent();
    touch(kPlus);
    run_with_messages(100);
    check(take_sent() == "BP041;", "+ moves the notch by one step");
    run_with_messages(500);
    check(take_sent() == "BP;UIMN0;UINF;", "and asks for it");
    set(radio_notch_freq_subject, 41);
    set(radio_notch_freq_subject, 40);
    run_with_messages(1500);

    const Place notch("Set_notch_by_touch", FilterHandle::Notch);
    finger(true, {notch.x, kRulerY}, 50);
    slide(notch.x, notch.x + 235 * notch.per_hz, 600);
    finger(false, {notch.x + 235 * notch.per_hz, kRulerY}, 200);
    const std::vector<std::string> sent = split_up(take_sent());
    const std::string last = sent.empty() ? "nothing" : sent.back();
    const int place = std::atoi(last.c_str() + 2);  // A step is 21 Hz
    check(sent.size() >= 3 && sent.size() <= 9 && last.starts_with("BP0") && place >= 50 && place <= 52, "a drag of the notch ends with " + last);
    run_with_messages(300);
    set(radio_notch_freq_subject, place);
    run_with_messages(1200);

    console("UINF060;");  // MULTI at the console now moves the same notch
    check(lv_subject_get_int(&radio_notch_freq_subject) == 60, "the value of ARCI is the place of the notch");
    take_sent();
    touch(kOff);
    check(take_sent() == "NT00;NT;UIMN0;" && !strip_open(), "OFF closes, and ARCI too");
    run_with_messages(500);
    ssb_again();
    check_picture("SSB_receive", "the notch is off");

    in_cw();
    set(radio_notch_subject, 2);
    set(radio_notch_freq_subject, 24);
    run_with_messages(1500);
    open_notch();
    check_picture("Set_notch_in_CW", "the notch in CW");
    touch(kAuto);
    check(take_sent().empty(), "AUTO is sent in CW");
    check_picture("Set_notch_in_CW", "AUTO says why not", "NOT IN CW");
    close_strip();
    out_of_cw();
}

// ---- What it costs

// The meters swing all the time, as far as they can
struct Cost {
    uint64_t largest = 0, all = 0;
    int frames = 0, ms_done = 0;
    void run(uint32_t ms) {
        for (uint32_t i = 0; i < ms; i++, ms_done++) {
            sim_reset_stats();
            if (ms_done % 50 == 0) {
                const int dots = ms_done % 100 == 0 ? 28 : 3;
                for (const Kind meter : {Kind::MainMeter, Kind::Alc, Kind::Swr, Kind::Compression}) event(meter, dots);
            }
            sim_run(1);
            largest = std::max<uint64_t>(largest, sim_stats.pixels);
            all += sim_stats.pixels;
            frames += sim_stats.pixels > 0;
        }
    }
    void print(const char *what) const {
        std::printf("%s: at most %u pixels in a frame, %u on average\n", what, static_cast<unsigned>(largest),
                    static_cast<unsigned>(frames > 0 ? all / frames : 0));
    }
};

void test_cost() {
    constexpr unsigned kMost = ui::kWide ? 55'000 : 20'000;
    // These are the costs of the filter. The S meter history beside it is drawn once a second, whatever the filter does
    set(radio_beside_filter_subject, static_cast<int>(ui::BesideFilter::LastTx));
    for (const bool large : {false, true}) for (const bool transmit : {false, true}) {
        set(radio_meters_at_top_subject, static_cast<int>(large ? ui::MetersAtTop::OneLarge : ui::MetersAtTop::Three));
        ssb_again();
        const std::string layout = std::string(large ? "One large meter" : "Three meters") + (transmit ? " on transmit, " : ", ");
        const auto drag = [&](const char *state, FilterHandle handle, float hz, const char *what) {
            const Place place(state, handle);
            finger(true, {place.x, kRulerY}, 200);
            Cost cost;
            for (int i = 0; i < 100; i++) {
                const float way = static_cast<float>(i < 50 ? i : 100 - i) / 50;
                sim_touch(true, px(place.x + way * hz * place.per_hz), px(kRulerY));
                cost.run(20);
            }
            finger(false, {place.x, kRulerY}, 200);
            cost.print((layout + what).c_str());
            check(cost.largest <= kMost, layout + what + " draws too much");
            run_with_messages(1500);
        };
        // On the air the large meter takes the place of the small filter, so the strip is opened before
        const auto go_on_air = [&] { if (transmit) event(Kind::Tx); };
        const auto receive = [] { event(Kind::Rx); run_with_messages(100); };
        open_filter();
        go_on_air();
        drag("Filter_by_touch", FilterHandle::LowCut, 600, "a drag of the low cut");
        drag("Filter_by_touch", FilterHandle::HighCut, -1000, "a drag of the high cut");
        close_strip();
        receive();
        set(radio_notch_subject, 2);
        set(radio_notch_freq_subject, 40);
        run_with_messages(1500);
        open_notch();
        go_on_air();
        drag("Set_notch_by_touch", FilterHandle::Notch, 1000, "a drag of the notch");
        close_strip();
        ssb_again();
        run_with_messages(500);

        Cost opening, turning, other_knob, closing;
        set(radio_sl_filter_subject, 4);
        opening.run(300);
        for (int i = 0; i < 20; i++) {
            set(radio_sl_filter_subject, i % 8);
            turning.run(100);
        }
        set(radio_sh_filter_subject, 10);
        other_knob.run(100);
        for (int position = 11; position >= 0; position--) {
            set(radio_sh_filter_subject, position);
            turning.run(100);
        }
        closing.run(2500);
        opening.print((layout + "the first step of a knob").c_str());
        turning.print((layout + "a knob of the low and the high cut").c_str());
        other_knob.print((layout + "from the low to the high cut").c_str());
        closing.print((layout + "the end of it").c_str());
        check(turning.largest <= kMost, layout + "a knob draws too much");
        receive();
        ssb_again();
    }
    set(radio_meters_at_top_subject, static_cast<int>(ui::MetersAtTop::Three));
    set(radio_beside_filter_subject, static_cast<int>(ui::BesideFilter::Signal));
    event(Kind::Rx);
    event(Kind::MainMeter, 21);
    ssb_again();
}

void test_nothing_runs_in_idle() {
    run_with_messages(3000);
    const int before = running_timers();
    turn(radio_sl_filter_subject, 3);
    run_with_messages(100);
    check(running_timers() > before, "a knob needs a timer");
    run_with_messages(2500);
    check(running_timers() == before, "a timer goes on after a knob");
    open_filter();
    run_with_messages(500);
    check(running_timers() == before, "a timer runs for an open filter");
    s_redrawn = 0;
    run_with_messages(2000);
    check(s_redrawn == 0, "an open filter is drawn again");
    close_strip();
    run_with_messages(500);
    check(running_timers() == before, "a timer goes on after the filter");
}

}  // namespace

int main() {
    start_receiving();

    test_a_drag();
    test_the_last_value_of_a_fast_drag();
    test_what_ends_a_drag();
    test_lock_forgets_what_was_not_sent();
    test_what_was_not_sent_yet();
    test_arci_takes_the_notch_of_a_finger();
    test_the_mark_stays_with_another_knob();
    test_width_and_shift_in_cw();
    test_notch_by_touch();
    test_cost();
    test_nothing_runs_in_idle();
    return result();
}
