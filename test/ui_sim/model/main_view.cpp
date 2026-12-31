// The five parts of the main screen and the tuner strip on the real state of the radio, compared with the same screen
// filled by hand from states/.
#include "model/main_view_bench.h"

namespace {

constexpr int kOff = 0, kOnKey = 1, kTune = 2;
constexpr ui::Point kOptions[] = {{120, 425}, {ui::kWide ? 365 : 336, 425}, {ui::kWide ? 610 : 568, 425}};

void open_tuner() {
    tap(FunctionKey::Tuner);
    run_with_messages(500);
}

void test_nothing_known() {
    sim_run(500);
    check(radio_state() == ui::RadioState::NoLink, "before the first message it looks as without a link");
    tap(FunctionKey::Preamp);
    tap(BottomKey::Split);
    check(take_sent().empty(), "without a link nothing is sent");
    tap_gear();
    check(std::exchange(s_settings_opened, 0) == 1, "the settings open without a link");

    run_with_messages(4200);
    check(take_sent() == "PS;PS;", "the power is asked until the radio answers");
    check(radio_state() == ui::RadioState::Receive, "the first message shows the screen");
    check_picture("Nothing_known", "what is not known is not shown as known");
    tap(FunctionKey::Preamp);
    check(take_sent() == "PA;", "a value that is not known is asked, not changed");
    tap(BottomKey::Split);
    check(take_sent() == "FR;FT;", "the split is asked too");
    // FA and FB come before the answer to IF
    post(radio_vfo_consolidated_subject, radio::VfoState{.a_hz = 14'195'000, .b_hz = 14'200'000});
    run_with_messages(100);
    tap(BottomKey::Split);
    check(take_sent() == "FR;FT;", "the frequencies do not tell the split");
    check(s_asks == 0, "a radio that did not say that it is on is not asked for everything");
    s_power = CatPowerReport::On;
    run_with_messages(1200);
    check(std::exchange(s_asks, 0) == 1, "PS1 starts the questions for everything");
    run_with_messages(12'000);
    check(std::exchange(s_asks, 0) == 1, "and they are asked once again later");
    take_sent();
}

void test_receive() {
    event(Kind::MainMeter, 21);
    ssb_again();
    check_picture("SSB_receive", "receive");
}

void test_equal_data() {
    // As the radio repeats itself: every subject tells the same again
    s_redrawn = 0;
    ssb_receive();
    for (lv_subject_t *subject : {&radio_vox_subject, &radio_mode_subject, &radio_sh_filter_subject, &radio_af_gain_subject,
                                  &radio_antenna_state_subject, macro_library_changed_subject()}) {
        lv_subject_notify(subject);
    }
    sim_run(100);
    check(s_redrawn == 0, "equal data is drawn again");
}

void test_one_update_for_many_values() {
    sim_run(100);
    s_redrawn_below = 0;
    for (int i = 0; i < 50; i++) {
        frequencies(14'195'000 + i, 14'200'000);
        set(radio_agc_subject, i % 3);
        set(radio_antenna_select_subject, i % 2);
    }
    sim_run(50);
    // In the end only the antenna is another one
    check(s_redrawn_below == 1, "150 changes at once draw " + std::to_string(s_redrawn_below) + " areas in the bottom row");

    s_redrawn_below = 0;
    sim_reset_stats();
    for (int i = 0; i < 200; i++) {  // For 1 s
        frequencies(14'195'000 + 10 * i, 14'200'000);
        set(radio_agc_subject, i % 2);
        sim_run(5);
    }
    check(s_redrawn_below <= 31, "a turning knob draws the bottom row " + std::to_string(s_redrawn_below) + " times in 1 s");
    std::printf("A turning knob draws %u pixels in a frame\n", static_cast<unsigned>(sim_stats.pixels / 30));
    ssb_again();
    check_picture("SSB_receive", "receive after many changes");
}

void test_cuts_that_meet() {
    set(radio_sh_filter_subject, 0);   // 1000
    set(radio_sl_filter_subject, 11);  // 1000
    check_picture("Equal_cuts", "a filter without width is known, too");
    ssb_again();
}

// A transmission changes nearly all, but only once
void test_large_changes_are_spread(unsigned most_allowed) {
    for (const Kind kind : {Kind::Tx, Kind::Rx}) {
        event(kind);
        const unsigned most = largest_picture(300);
        std::printf("%s draws at most %u pixels in a picture\n", kind == Kind::Tx ? "Transmit" : "Receive", most);
        check(most <= most_allowed, "too much is drawn in one picture");
    }
    ssb_again();
}

// Words and Morse code, with the new values of all meters in the same moment
void test_moving_meters() {
    constexpr unsigned kMost = ui::kWide ? 55'000 : 20'000;
    struct Way {
        const char *name;
        uint32_t on_ms, off_ms;
        bool processor;
        int swr, alc, compression;
        bool peak_hold = false;
    };
    static constexpr Way kWays[] = {
        {"Speech", 200, 130, false, 4, 15, 0},
        {"Speech with PROC", 200, 130, true, 4, 15, 12},
        {"CW", 60, 60, false, 4, 15, 0},
        // Into a poor match. After a pause ALC and COMP start from 0, too
        {"Speech, SWR 3", 200, 130, false, 15, 21, 0},
        {"CW, SWR 3", 60, 60, false, 15, 21, 0},
        {"Slow words, SWR 3", 200, 1500, false, 15, 21, 0},
        {"Everything at full scale", 200, 130, false, 30, 30, 0},
        {"Everything with PROC", 200, 1500, true, 30, 30, 30},
        {"Everything with peak hold", 200, 1500, false, 30, 30, 0, true},
    };
    const int peak_hold = lv_subject_get_int(&radio_peak_hold_enabled_subject);
    for (const Way &way : kWays) {
        set(radio_proc_subject, way.processor);
        set(radio_peak_hold_enabled_subject, way.peak_hold);
        event(Kind::Tx);
        const auto levels = [&](bool on) {
            event(Kind::MainMeter, on ? 30 : 0);
            event(Kind::Swr, on ? way.swr : 0);
            event(Kind::Alc, on ? way.alc : 0);
            if (way.processor) event(Kind::Compression, on ? way.compression : 0);
            return largest_picture(on ? way.on_ms : way.off_ms);
        };
        const unsigned first = levels(true);
        unsigned most = levels(false);
        for (int i = 0; i < 10; i++) most = std::max({most, levels(true), levels(false)});
        std::printf("%s draws at most %u pixels in a picture, and %u at its start\n", way.name, most, first);
        check(most <= kMost, "the meters draw too much in one picture");
        event(Kind::Rx);
        event(Kind::MainMeter, 21);
        run_with_messages(300);
    }
    set(radio_peak_hold_enabled_subject, peak_hold);
    set(radio_proc_subject, 0);
    ssb_again();
}

void test_transmit() {
    event(Kind::Tx);
    event(Kind::MainMeter, 24);
    event(Kind::Swr, 4);
    event(Kind::Alc, 15);
    run_with_messages(400);
    check_picture("SSB_transmit", "transmit");
    set(radio_proc_subject, 1);
    event(Kind::Compression, 12);
    check_picture("Transmit_with_PROC", "transmit with the processor");
    set(radio_proc_subject, 0);
    take_sent();

    for (const BottomKey key : {BottomKey::Mode, BottomKey::Band, BottomKey::Split, BottomKey::Xit}) {
        tap(key);
        check(take_sent().empty(), "on air this key sends nothing");
        check_picture("Refused_on_air", "refused on air", "ON AIR");
        run_with_messages(1500);
    }
    check_picture("SSB_transmit", "the message goes away");
    tap_frequency();
    check_picture("Refused_on_air", "the frequency on air", "ON AIR");
    run_with_messages(1500);
    take_sent();
    tap(FunctionKey::Preamp);
    check(take_sent() == "PA0;PA;", "the preamplifier works on air");
    set(radio_preamp_subject, 1);
    event(Kind::Rx);
    event(Kind::MainMeter, 21);
    ssb_again();
    check_picture("SSB_receive", "receive again");
}

void test_tuning() {
    tap(FunctionKey::Tuner);
    check(take_sent().empty(), "a tap on AT sends nothing");
    check_picture("Choose_tuner", "a tap on AT opens the strip");
    run_with_messages(500);
    s_redrawn = 0;
    ssb_receive();
    lv_subject_notify(&radio_at_status_subject);
    sim_run(100);
    check(s_redrawn == 0, "equal data is drawn again with the strip open");

    tap(kOptions[kOff].x, 425);
    check(take_sent() == "AC000;AC;", "OFF is sent");
    set(radio_at_status_subject, 1);  // ARCI's answer: the receive path cannot be set
    open_tuner();
    check_picture("Choose_tuner_out", "the tuner is off");
    tap(kOptions[kOnKey].x, 425);
    check(take_sent() == "AC010;AC;", "IN is sent");
    check_picture("SSB_receive", "the strip closes, and the tuner is in at once");
    run_with_messages(500);

    open_tuner();
    finger(true, kOptions[kTune], 1500);
    check(take_sent().empty(), "TUNE is sent before the finger is lifted");
    s_tunes_wanted++;
    finger(false, kOptions[kTune], 35);
    check(take_sent() == "AC111;AC;", "TUNE is sent");
    for (int i = 0; i < 20; i++) tap(kOptions[kTune].x, 425);
    check(take_sent().find("AC") == std::string::npos, "TUNE is sent again by the next touches");
    ssb_again();
    check_picture("SSB_receive", "the tuner does not work before the radio says so");

    event(Kind::Tuner, 1);
    event(Kind::TxTune);
    event(Kind::MainMeter, 6);
    set(radio_at_status_subject, 7);
    run_with_messages(300);
    check_picture("Tuning", "the tuner works");
    open_tuner();
    check_picture("Choose_tuner_while_tuning", "the strip opens while the tuner works");
    take_sent();
    tap(kOptions[kTune].x, 425);
    check(take_sent() == "AC010;AC;", "TUNE stops the tuner");
    event(Kind::Tuner, 0);
    event(Kind::Rx);
    event(Kind::MainMeter, 21);
    ssb_again();
}

void test_tune_when_its_meaning_changes() {
    for (int i = 0; i < 10; i++) {
        const int before = i % 2;
        event(Kind::Tuner, before);
        run_with_messages(100);
        open_tuner();
        take_sent();
        finger(true, kOptions[kTune], 100 + 4 * i);
        set(radio_af_gain_subject, 100 + i);
        sim_run(1);  // The screen is filled now, and not again in the next 33 ms
        event(Kind::Tuner, 1 - before);
        finger(false, kOptions[kTune], 35);
        for (int i = 0; i < 4; i++) tap(kOptions[kTune].x, 425);
        check(take_sent().find("AC") == std::string::npos, "TUNE is sent when its meaning has just changed");
        run_with_messages(500);
        if (before == 1) s_tunes_wanted++;
        tap(kOptions[kTune].x, 425);
        check(take_sent().starts_with(before == 1 ? "AC111;AC;" : "AC010;AC;"), "TUNE does the other thing later");
        event(Kind::Tuner, 0);
        run_with_messages(500);
    }
    ssb_again();
}

void test_tune_is_refused_on_air() {
    const auto receive_again = [] {
        event(Kind::Rx);
        event(Kind::MainMeter, 21);
        ssb_again();
    };
    open_tuner();
    event(Kind::Tx);
    run_with_messages(500);
    take_sent();
    tap(kOptions[kTune].x, 425);
    check(take_sent().find("AC") == std::string::npos, "TUNE is sent on air");
    check_picture("Choose_tuner_refused_on_air", "TUNE on air", "ON AIR");
    receive_again();

    // The transmission starts under the finger
    for (const uint32_t held : {1, 20, 100, 1000}) {
        open_tuner();
        take_sent();
        finger(true, kOptions[kTune], 200);
        event(Kind::Tx);
        finger(true, kOptions[kTune], held);
        finger(false, kOptions[kTune], 35);
        check(take_sent().find("AC") == std::string::npos,
              "TUNE is sent " + std::to_string(held) + " ms after the transmission started under the finger");
        receive_again();
    }
}

void test_tuner_strip_stays_and_closes() {
    open_tuner();
    s_can_send = false;
    for (const ui::Point &option : kOptions) tap(option.x, option.y);
    s_can_send = true;
    run_with_messages(3000);
    check(take_sent().find("AC") == std::string::npos, "what could not be sent is tried again");
    check_picture("Choose_tuner", "the strip stays when nothing could be sent");

    set(radio_lock_subject, 1);
    check_picture("Locked", "LOCK closes the strip");
    tap(kOptions[kTune].x, 425);
    check(take_sent().empty(), "TUNE is sent while locked");
    tap(FunctionKey::Tuner);
    check_picture("Refused_when_locked", "AT opens nothing while locked", "LOCKED");
    set(radio_lock_subject, 0);
    run_with_messages(1600);
    open_tuner();

    event(Kind::Tx);
    run_with_messages(300);
    event(Kind::Rx);
    event(Kind::MainMeter, 21);
    run_with_messages(2500);
    check_picture("Choose_tuner", "a transmission leaves the strip open");

    s_redrawn_below = 0;
    set(radio_agc_subject, 3);
    frequencies(14'195'000, 14'200'000);
    run_with_messages(300);
    check(s_redrawn_below == 0, "the row behind the strip is filled");
    // The meters alone go on meanwhile
    for (const int dots : {9, 25, 21}) {
        event(Kind::MainMeter, dots);
        run_with_messages(100);
    }
    check(s_redrawn_below == 0, "the meters fill the row behind the strip");
    tap(kClose.x, kClose.y);
    check(s_redrawn_below > 0, "the row is not filled when the strip closes");
    run_with_messages(1500);
    lv_obj_invalidate(s_screen);
    sim_refresh_us();
    const auto closed = picture();
    lv_subject_notify(&radio_agc_subject);  // The same value again fills the row anew
    run_with_messages(100);
    lv_obj_invalidate(s_screen);
    sim_refresh_us();
    check(closed == picture(), "what was left for later is not all drawn when the strip closes");
    ssb_again();
    check(take_sent().empty(), "CLOSE sends something");
    check_picture("SSB_receive", "CLOSE closes the strip");
}

// A double tap to wake the display: only its first contact is taken by the screensaver
void test_tuner_strip_closes_in_the_dark() {
    const ui::Point tune = kOptions[kTune];
    const auto by_console = [] {
        screensaver_request_backlight(0);
        run_with_messages(200);
    };
    const auto by_time = [] {
        screensaver_set_timeout(SCREENSAVER_5_MIN);
        run_with_messages(302'000);
        screensaver_set_timeout(SCREENSAVER_DISABLED);
    };
    for (const bool console : {true, false}) {
        for (const uint32_t gap : {35, 100, 300, 900}) {
            const std::string what = std::string(console ? "console" : "time") + ", gap " + std::to_string(gap);
            open_tuner();
            const int before = s_tunes_sent;
            console ? by_console() : by_time();
            check(s_backlight == 0, "dark: " + what);
            finger(true, tune, 35);
            finger(false, tune, gap);
            check(s_backlight != 0, "the first contact wakes: " + what);
            finger(true, tune, 35);
            finger(false, tune, 100);
            check(s_tunes_sent == before, "a double tap to wake starts the tuner: " + what);
            ssb_again();
            check_picture("SSB_receive", "the strip is closed after the dark: " + what);
        }
    }

    // The brightness of the settings
    open_tuner();
    screensaver_set_brightness(0);
    check(s_backlight == 1, "a brightness of the settings never makes a dark display without its cover");
    ssb_again();
    check_picture("SSB_receive", "the strip closes when the brightness changes");
    screensaver_set_brightness(200);

    // It goes dark, or so dim that it may look dark, while the finger is on TUNE
    for (const uint8_t level : {0, 1}) {
        for (const uint32_t held : {20, 200, 1000}) {
            const std::string what = "level " + std::to_string(level) + ", held for " + std::to_string(held);
            open_tuner();
            const int before = s_tunes_sent;
            finger(true, tune, 100);
            screensaver_request_backlight(level);
            sim_run(41);
            finger(true, tune, held);
            finger(false, tune, 100);
            check(s_tunes_sent == before, "TUNE is sent after the display went dark under the finger: " + what);
            screensaver_request_backlight(200);
            ssb_again();
            check_picture("SSB_receive", "the strip is closed: " + what);
        }
    }

    // Lifted in the same moment. TUNE counts only while the display is lit
    for (uint32_t delay = 0; delay <= 45; delay++) {
        open_tuner();
        const int before = s_tunes_sent;
        finger(true, tune, 100);
        screensaver_request_backlight(0);
        sim_run(delay);
        const int most = s_backlight != 0 ? 1 : 0;
        finger(false, tune, 100);
        const int sent = s_tunes_sent - before;
        check(sent <= most, "lifted " + std::to_string(delay) + " ms after the request for dark");
        s_tunes_wanted += sent;
        screensaver_request_wake();
        ssb_again();
    }

    // Dark and touch in the same moment, and woken by the console between two contacts
    for (uint32_t delay = 0; delay <= 80; delay += 5) {
        open_tuner();
        const int before = s_tunes_sent;
        screensaver_request_backlight(0);
        sim_run(delay);
        const bool lit = s_backlight != 0;
        finger(true, tune, 45);
        finger(false, tune, 35);
        screensaver_request_wake();
        finger(true, tune, 45);
        finger(false, tune, 35);
        check(s_tunes_sent == before, "dark " + std::to_string(delay) + " ms before the touch" + (lit ? ", still lit" : ""));
        ssb_again();
    }
}

void test_split() {
    frequencies(14'195'000, 14'202'300);
    run_with_messages(200);
    take_sent();
    tap(BottomKey::Split);
    check(take_sent() == "FR0;FT1;FR;FT;", "split on is sent");
    check_picture("Split_pile_up", "split is shown at once");
    frequencies(14'195'000, 14'202'300, true);
    run_with_messages(1500);
    check_picture("Split_pile_up", "split stays after the answer");

    event(Kind::Tx);
    run_with_messages(200);
    check_picture("Split_transmit", "the transmit frequency comes up");
    event(Kind::Rx);
    run_with_messages(200);
    take_sent();

    tap(BottomKey::Split);
    check(take_sent() == "FT0;FR;FT;", "split off is sent");
    run_with_messages(200);
    run_with_messages(1200);
    check_picture("Split_pile_up", "a split that the radio did not switch off comes back");
    frequencies(14'195'000, 14'200'000);
    run_with_messages(200);
    check_picture("SSB_receive", "split off");
}

void test_keys_show_at_once() {
    struct Case {
        FunctionKey key;
        lv_subject_t *subject;
        int value;
        const char *sent;
    };
    const Case cases[] = {
        {FunctionKey::Vox, &radio_vox_subject, 1, "VX1;VX;"},
        {FunctionKey::Proc, &radio_proc_subject, 1, "PR1;PR;"},
        {FunctionKey::Preamp, &radio_preamp_subject, 0, "PA0;PA;"},
        {FunctionKey::Attenuator, &radio_att_subject, 1, "RA01;RA;"},
    };
    for (const Case &c : cases) {
        tap(c.key);
        check(take_sent() == c.sent, std::string(c.sent) + " is sent");
        check(lv_subject_get_int(c.subject) == c.value, std::string(c.sent) + " is shown at once");
    }
    ssb_again();
    tap(BottomKey::Rit);
    check(take_sent() == "RT1;RT;" && lv_subject_get_int(&radio_rit_status_subject) == 1, "RIT goes on");
    tap(BottomKey::Rit);
    check(take_sent() == "RT0;RT;", "RIT goes off");
    s_settings.antenna_switch_enabled = false;
    tap(BottomKey::Antenna);
    check(take_sent().empty(), "an antenna that is only shown sends nothing");
    s_settings.antenna_switch_enabled = true;
    const std::string data = switch_data();
    check(data.starts_with("DA1;DA;PR;") && data.find("SH;") != std::string::npos, "DATA is sent before the questions about its filter");
    set(radio_data_mode_subject, 0);
    take_sent();
    tap(FunctionKey::Xvtr);
    check(take_sent().empty(), "the transverter has no choice yet");

    s_can_send = false;
    const int before = lv_subject_get_int(&radio_preamp_subject);
    tap(FunctionKey::Preamp);
    check(lv_subject_get_int(&radio_preamp_subject) == before, "what could not be sent is not shown");
    s_can_send = true;
    ssb_again();
}

// The mode carries an amber "-D" while DATA is on. CW and FSK have no DATA, whatever was last known
void test_data_suffix() {
    constexpr struct {
        int mode;
        const char *name;
        bool has_data;
    } kModes[] = {{1, "LSB", true}, {2, "USB", true}, {3, "CW", false},    {4, "FM", true},
                  {5, "AM", true},  {6, "FSK", false}, {7, "CW-R", false}, {9, "FSK-R", false}};
    for (const auto &mode : kModes) {
        set(radio_mode_subject, mode.mode);
        // The value of the MODE field, without the name above it
        const auto field = [](int data) {
            set(radio_data_mode_subject, data);
            run_with_messages(100);
            lv_obj_invalidate(s_screen);
            sim_refresh_us();
            const auto all = picture();
            std::vector<uint16_t> value;
            for (int y = px(ui::main_layout::kBottomRowY + 36); y < px(ui::main_layout::kBottomRowY + 68); y++) {
                const auto row = all.begin() + y * ui::kScreenWidthPx;
                value.insert(value.end(), row + px(ui::main_layout::column_x(0)), row + px(ui::main_layout::column_x(2)));
            }
            return value;
        };
        const auto amber = [](const std::vector<uint16_t> &value) {
            return std::count(value.begin(), value.end(), lv_color_to_u16(ui::color::kOn));
        };
        const auto unknown = field(-1), off = field(0), on = field(1);
        const std::string name = mode.name;
        check(off == unknown, name + ": DATA that is not known does not look like off");
        check(amber(off) == 0, name + ": DATA off has a suffix");
        check((amber(on) > 0) == mode.has_data && (on != off) == mode.has_data,
              name + (mode.has_data ? ": DATA on has no suffix" : ": there is a suffix in a mode without DATA"));
    }
    ssb_again();
}

void test_cw_with_rit() {
    kenwood_if_data_t data = {};
    data.mode = 3;
    data.rit_on = true;
    data.rit_xit_frequency = 120;
    post(radio_if_data_subject, data);
    set(radio_cw_bandwidth_subject, 500);
    set(radio_cw_pitch_hz_subject, 700);
    set(radio_vox_subject, 1);
    set(radio_nr_subject, 0);
    set(radio_data_mode_subject, -1);  // Never answered in CW: there is no DATA, so OFF is right
    antenna(2);
    frequencies(7'025'300, 7'030'000);
    event(Kind::MainMeter, 15);
    run_with_messages(2500);
    check_picture("CW_with_RIT", "CW with RIT");
    event(Kind::Tx);
    run_with_messages(400);
    check_picture("CW_transmit", "RIT is not added on transmit");
    event(Kind::Rx);
    run_with_messages(400);
    take_sent();

    tap(FunctionKey::Proc);
    check(take_sent() == "UICG;", "CARR asks ARCI for the carrier level");
    s_console = radio::parse_console_message("UICG050;");
    run_with_messages(100);
    check(radio_model().turned_value().has_value(), "the carrier level is open");
    tap(FunctionKey::Proc);
    check(take_sent() == "UIMN0;" && !radio_model().turned_value(), "a second tap closes it");
    data.rit_on = false;
    data.rit_xit_frequency = 0;
    post(radio_if_data_subject, data);
    ssb_again();
}

void test_memory_channel() {
    set(radio_mode_subject, 4);
    antenna(3);
    post(radio_vfo_consolidated_subject,
         radio::VfoState{.a_hz = 14'195'000, .b_hz = 14'200'000, .memory_hz = 51'810'000, .receive = radio::Vfo::Memory,
                         .transmit = radio::Vfo::Memory, .split_known = true, .memory_channel = 12});
    memory_channel_data_t answer = {};
    answer.valid = true;
    answer.channel = 12;
    std::snprintf(answer.name, sizeof answer.name, "RV48");
    post(radio_memory_channel_subject, answer);
    event(Kind::MainMeter, 21);
    run_with_messages(2500);
    check_picture("Memory_channel", "a memory channel");
    take_sent();
    tap(BottomKey::Split);
    check(take_sent().empty(), "split on a channel");
    tap(FunctionKey::Notch);
    check_picture("Memory_channel", "the notch says why not", "NOT IN FM");
    check(take_sent().empty(), "the notch in FM sends something");
    run_with_messages(2000);
    tap(BottomKey::Agc);
    check_picture("Memory_channel", "the AGC opens nothing in FM", "NOT IN FM");
    check(take_sent().empty(), "the AGC in FM sends something");
    ssb_again();
    check_picture("SSB_receive", "back from the channel");
}

void test_locked() {
    set(radio_lock_subject, 1);
    run_with_messages(100);
    check_picture("Locked", "locked");
    tap(FunctionKey::Preamp);
    check(take_sent().empty(), "nothing is sent while locked");
    check_picture("Refused_when_locked", "refused when locked", "LOCKED");
    set(radio_lock_subject, 0);
    run_with_messages(1600);
    check_picture("SSB_receive", "unlocked");
}

void test_gains() {
    set(radio_af_gain_subject, 114);
    set(radio_af_gain_subject, 115);
    run_with_messages(100);
    check_picture("Turn_AF_gain", "the AF gain is shown");
    run_with_messages(1500);
    check_picture("Turn_AF_gain", "it stays for 2 s");
    run_with_messages(600);
    check_picture("SSB_receive", "then it goes away");
}

void test_antenna_switch() {
    const auto bottom_changes = [](const char *what) {
        s_redrawn = 0;
        run_with_messages(400);
        check(s_redrawn > 0, what);
    };
    s_switch_connected = false;
    bottom_changes("a switch that does not answer is shown");
    s_switch_connected = true;
    bottom_changes("a switch that is back is shown");
    s_settings.antenna_switch_enabled = false;
    bottom_changes("without the switch the number is shown");
    s_settings.antenna_switch_enabled = true;
    run_with_messages(400);
    check_picture("SSB_receive", "the name is back");
}

void test_link_lost() {
    open_tuner();
    s_arci_answers = false;
    s_message = false;
    sim_run(40'000);
    check(radio_state() == ui::RadioState::NoLink, "the link is lost");
    take_sent();
    tap(kOptions[kTune].x, 425);
    tap(FunctionKey::Preamp);
    tap(BottomKey::Rit);
    tap_filter();
    check(take_sent().empty(), "without a link nothing is sent");
    sim_save_png(ui::kWide ? "main_view_lost_1280x720.png" : "main_view_lost_800x480.png");
    s_arci_answers = true;
    event(Kind::MainMeter, 21);
    run_with_messages(3000);
    event(Kind::MainMeter, 21);
    run_with_messages(2000);
    check_picture("SSB_receive", "the link is back");
    take_sent();
}

void test_radio_off() {
    open_tuner();
    s_power = CatPowerReport::Off;
    run_with_messages(1200);
    check_picture("Radio_off", "the radio is off");
    s_settings_opened = 0;
    tap(FunctionKey::Preamp);
    tap(BottomKey::Split);
    tap_frequency();
    check(take_sent().empty(), "a radio that is off gets nothing");
    tap_gear();
    check(s_settings_opened == 1, "the settings open with the radio off");
    run_with_messages(1000);  // "On" is ignored for 2 s after "off"
    s_power = CatPowerReport::On;
    event(Kind::MainMeter, 21);
    run_with_messages(1200);
    event(Kind::MainMeter, 21);
    ssb_again();
    check_picture("SSB_receive", "the radio is on again");
}

void test_large_meter() {
    choose(radio_meters_at_top_subject, ui::MetersAtTop::OneLarge);
    check_picture("SSB_receive", "one large meter");
    test_equal_data();
    test_large_changes_are_spread(ui::kWide ? 185'000 : 80'000);  // Less than a strip that opens
    test_moving_meters();
    take_sent();
    tap(ui::top_layout::half::kRightX + 40, 50);
    check_picture("Filter_by_touch", "the filter opens its strip from the other place");
    run_with_messages(500);
    tap(kClose.x, kClose.y);
    ssb_again();
    s_settings_opened = 0;
    tap(ui::top_layout::half::kGearX + 10, 20);
    check(s_settings_opened == 1, "the gear answers in its other place");

    set(radio_af_gain_subject, 114);
    set(radio_af_gain_subject, 115);
    check_picture("Turn_AF_gain", "a turned value beside the large meter");
    run_with_messages(2200);
    event(Kind::Tx);
    event(Kind::MainMeter, 24);
    event(Kind::Swr, 4);
    event(Kind::Alc, 15);
    run_with_messages(400);
    check_picture("SSB_transmit", "transmit with the large meter");
    choose(radio_meters_at_top_subject, ui::MetersAtTop::Three);
    check_picture("SSB_transmit", "three meters again, on air");
    choose(radio_meters_at_top_subject, ui::MetersAtTop::OneLarge);
    event(Kind::Rx);
    event(Kind::MainMeter, 21);
    ssb_again();

    open_tuner();
    check_picture("Choose_tuner", "the strip with the large meter");
    take_sent();
    s_settings_opened = 0;
    tap(ui::top_layout::half::kRightX + 40, 50);
    tap(ui::top_layout::half::kGearX + 10, 20);
    check(take_sent().empty() && s_settings_opened == 0, "the filter and the gear answer behind a strip");
    test_equal_data();
    frequencies(14'195'000, 14'202'300, true);
    check_picture("Choose_tuner_split_pile_up", "split while the strip is open");
    event(Kind::Tx);
    event(Kind::MainMeter, 24);
    event(Kind::Swr, 4);
    event(Kind::Alc, 15);
    run_with_messages(400);
    check_picture("Choose_tuner_split_transmit", "transmit in split while the strip is open");
    frequencies(14'195'000, 14'200'000);
    take_sent();
    tap(kOptions[kTune].x, 425);
    check(take_sent().find("AC") == std::string::npos, "TUNE is sent on air");
    check_picture("Choose_tuner_refused_on_air", "TUNE on air with the large meter", "ON AIR");
    event(Kind::Rx);
    event(Kind::MainMeter, 21);
    run_with_messages(2500);
    set(radio_af_gain_subject, 114);
    set(radio_af_gain_subject, 115);
    check_picture("Choose_tuner_turn_AF_gain", "a turned value while the strip is open");
    run_with_messages(2200);
    choose(radio_meters_at_top_subject, ui::MetersAtTop::Three);
    check_picture("Choose_tuner", "three meters while the strip is open");
    choose(radio_meters_at_top_subject, ui::MetersAtTop::OneLarge);
    tap(kClose.x, kClose.y);
    check_picture("SSB_receive", "CLOSE with the large meter");
    choose(radio_meters_at_top_subject, ui::MetersAtTop::OneLarge);
    event(Kind::Rx);
    event(Kind::MainMeter, 21);
    ssb_again();
    check_picture("SSB_receive", "receive with the large meter");
    s_power = CatPowerReport::Off;
    run_with_messages(2200);
    check_picture("Radio_off", "the radio is off with the large meter");
    s_power = CatPowerReport::On;
    event(Kind::MainMeter, 21);
    run_with_messages(1200);
    event(Kind::MainMeter, 21);
    choose(radio_meters_at_top_subject, ui::MetersAtTop::Three);
    ssb_again();
    check_picture("SSB_receive", "three meters again");
}

}  // namespace

int main() {
    start();
    test_nothing_known();
    test_receive();
    test_equal_data();
    test_data_suffix();
    test_one_update_for_many_values();
    test_cuts_that_meet();
    test_large_changes_are_spread(ui::kWide ? 72'000 : 30'000);
    test_moving_meters();
    test_transmit();
    test_tuning();
    test_tune_when_its_meaning_changes();
    test_tune_is_refused_on_air();
    test_tuner_strip_stays_and_closes();
    test_tuner_strip_closes_in_the_dark();
    test_split();
    test_keys_show_at_once();
    test_cw_with_rit();
    test_memory_channel();
    test_locked();
    test_gains();
    test_antenna_switch();
    test_link_lost();
    test_radio_off();
    test_large_meter();

    return result();
}
