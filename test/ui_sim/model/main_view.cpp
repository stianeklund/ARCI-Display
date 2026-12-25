// The main screen with the real subjects, RadioModel and touch rules. The messages of the radio are set as the parser
// sets them, and the result is compared with the same screen filled by hand from states/.
#include "main_view.h"

#include <algorithm>
#include <cstdio>
#include <string>
#include <string_view>
#include <utility>

#include "antenna_control.h"
#include "cat_polling.h"
#include "gfx/lcd_init.h"
#include "macro_library.h"
#include "main_screen/layout.h"
#include "main_screen/top_layout.h"
#include "main_view_parts.h"
#include "radio/radio_subjects.h"
#include "radio_model.h"
#include "screen.h"
#include "screensaver.h"
#include "settings_boot.h"
#include "states.h"
#include "uart.h"
#include "ui.h"
#include "websocket_client.h"

namespace {
using radio::RadioEvent;
using Kind = RadioEvent::Kind;
using ui::BottomKey;
using ui::FunctionKey;
using ui::px;

// The other side of the screen
std::string s_sent;
bool s_message = false;
bool s_arci_answers = true;
bool s_can_send = true;
CatPowerReport s_power = CatPowerReport::None;
radio::ConsoleMessage s_console;
int s_asks = 0;  // For all values of the radio
user_settings_t s_settings = {};
bool s_switch_connected = true;
int s_bottom_fills = 0;  // The name of the antenna is read once each time the bottom row is filled
int s_settings_opened = 0;
uint8_t s_backlight = 200, s_last_backlight = 200;
radio::MacroStore s_macros;
lv_subject_t s_macros_changed;

int s_tunes_sent = 0, s_tunes_wanted = 0;  // AC111; makes the radio transmit

int s_failures = 0;
lv_obj_t *s_screen = nullptr;
int s_redrawn = 0;  // Areas marked to be drawn again, without the clock
bool s_drawing = false;  // LVGL then sends the event of a marked area to ask how to round its strips

void check(bool good, const std::string &what) {
    if (good) return;
    std::printf("FAILED: %s\n", what.c_str());
    s_failures++;
}

std::string take_sent() { return std::exchange(s_sent, {}); }

// ---- Messages of the radio

template <typename T>
void post(lv_subject_t &subject, const T &value) {
    *static_cast<T *>(const_cast<void *>(lv_subject_get_pointer(&subject))) = value;
    lv_subject_notify(&subject);
}

void event(Kind kind, int value = 0) { post(radio_event_subject, RadioEvent{kind, static_cast<uint8_t>(value)}); }
void set(lv_subject_t &subject, int value) { lv_subject_set_int(&subject, value); }

void run_with_messages(uint32_t ms) {
    for (uint32_t done = 0; done < ms; done += 100) {
        s_message = true;
        sim_run(100);
    }
}

void frequencies(uint32_t a, uint32_t b, bool split = false) {
    post(radio_vfo_consolidated_subject,
         radio::VfoState{.a_hz = a, .b_hz = b, .transmit = split ? radio::Vfo::B : radio::Vfo::A, .split = split,
                         .split_known = true});
}

void antenna(int active) {
    antenna_system_state_t state = {};
    state.active_antenna = static_cast<uint8_t>(active);
    state.reported = true;
    post(radio_antenna_state_subject, state);
}

void ssb_receive() {
    kenwood_if_data_t data = {};
    data.mode = 2;
    post(radio_if_data_subject, data);
    set(radio_data_mode_subject, 0);
    set(radio_sh_filter_subject, 9);  // 2800
    set(radio_sl_filter_subject, 3);  // 200
    set(radio_filter_subject, 1);
    set(radio_agc_subject, 1);
    set(radio_vox_subject, 0);
    set(radio_proc_subject, 0);
    set(radio_at_status_subject, 3);
    set(radio_preamp_subject, 1);
    set(radio_att_subject, 0);
    set(radio_notch_subject, 0);
    set(radio_nr_subject, 1);
    set(radio_nb_subject, 1);
    set(radio_af_gain_subject, 115);
    set(radio_rf_gain_subject, 255);
    set(radio_antenna_select_subject, 0);
    set(radio_lock_subject, 0);
    antenna(1);
    frequencies(14'195'000, 14'200'000);
}

void ssb_again() {
    ssb_receive();
    run_with_messages(2500);
    take_sent();
}

// ---- The screen

constexpr ui::Rect clock_area(float x) {
    constexpr float kHeight = 1.2f * static_cast<float>(ui::top_layout::kClockSize);
    return {x - 2, ui::main_layout::kFirstLineY - kHeight / 2, ui::top_layout::kClockWidth + 4, kHeight};
}
constexpr ui::Rect kClock = clock_area(ui::top_layout::kClockX), kOffClock = clock_area(ui::main_layout::kMargin);
constexpr ui::Rect kClockWithLargeMeter = clock_area(ui::top_layout::half::kClockX);

bool large_meter() { return lv_subject_get_int(&radio_meters_at_top_subject) == static_cast<int>(ui::MetersAtTop::OneLarge); }

bool in_clock(int x, int y) {
    // On the left there are meters below it
    const bool off = radio_model().link() == radio::LinkMonitor::State::RadioOff;
    const ui::Rect &at = off ? kOffClock : large_meter() ? kClockWithLargeMeter : kClock;
    return x >= px(at.x) && x <= px(at.x + at.w) && y >= px(at.y) && y <= px(at.y + at.h);
}

// The meters have a test of their own: they are the ones of the model here
void check_picture(const char *state, const std::string &what, const char *message = "") {
    run_with_messages(100);
    lv_obj_invalidate(s_screen);
    sim_refresh_us();
    const auto shown = picture();
    const std::string file = std::string("main_view_") + state + (ui::kWide ? "_1280x720.png" : "_800x480.png");
    sim_save_png(file.c_str());

    ui::MainScreen expected;
    lv_screen_load(expected.create({}));
    ui::TopPanelData top = top_panel_state(state);
    const auto f = radio_model().meter_fractions();
    top.meters = {f.signal, f.signal_peak, f.power, f.power_peak, f.alc, f.compression, f.swr, f.high_swr};
    expected.show_top(top);
    state = without_large_meter(state);
    expected.show_field(field_state(state));
    expected.show_functions(function_row_state(state));
    expected.show_bottom(bottom_row_state(state));
    expected.show_key_names(key_names_state(state));
    expected.show_strip(strip_state(state));
    expected.show_message(message);
    sim_refresh_us();
    const auto wanted = picture();
    lv_screen_load(s_screen);
    sim_refresh_us();

    int wrong = 0, left = ui::kScreenWidthPx, right = 0, top_px = ui::kScreenHeightPx, bottom = 0;
    for (int y = 0; y < ui::kScreenHeightPx; y++) {
        for (int x = 0; x < ui::kScreenWidthPx; x++) {
            const size_t at = static_cast<size_t>(y) * ui::kScreenWidthPx + x;
            if (shown[at] == wanted[at] || in_clock(x, y)) continue;
            wrong++;
            left = std::min(left, x), right = std::max(right, x), top_px = std::min(top_px, y), bottom = std::max(bottom, y);
        }
    }
    check(wrong == 0, what + ": " + std::to_string(wrong) + " pixels differ in " + std::to_string(left) + "," +
                          std::to_string(top_px) + " to " + std::to_string(right) + "," + std::to_string(bottom));
}

void tap(float x, float y) {
    sim_touch(true, px(x), px(y));
    sim_run(35);
    sim_touch(false, px(x), px(y));
    sim_run(35);
}

float middle_of(int column) { return ui::main_layout::column_x(column) + ui::main_layout::kColumnPitch / 2; }
void tap(FunctionKey key) { tap(middle_of(static_cast<int>(key)), 125); }
void tap(BottomKey key) {
    const int number = static_cast<int>(key);
    // The antenna is in columns 4 and 5
    tap(middle_of(key == BottomKey::Antenna ? 4 : number < 4 ? number : number + 2), 405);
}
void tap_filter() { tap(ui::top_layout::kFilterX + 40, 50); }
void tap_gear() { tap(ui::kWidth - 20, 20); }
void tap_frequency() { tap(ui::kWidth / 2, 220); }

constexpr int kOut = 0, kIn = 1, kTune = 2;
constexpr ui::Point kOptions[] = {{120, 425}, {ui::kWide ? 365 : 336, 425}, {ui::kWide ? 610 : 568, 425}};
constexpr ui::Point kClose = {ui::kWidth - 50, 440};
void finger(bool down, ui::Point at, uint32_t ms) {
    sim_touch(down, px(at.x), px(at.y));
    sim_run(ms);
}
void open_tuner() {
    tap(FunctionKey::Tuner);
    run_with_messages(500);
}

// ---- Tests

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
    tap(BottomKey::Data);
    tap(FunctionKey::Notch);
    check(take_sent().empty(), "without a mode DATA and NOTCH do nothing");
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
                                  &radio_antenna_names_subject, &s_macros_changed}) {
        lv_subject_notify(subject);
    }
    sim_run(100);
    check(s_redrawn == 0, "equal data is drawn again");
}

void test_one_update_for_many_values() {
    sim_run(100);
    s_bottom_fills = 0;
    for (int i = 0; i < 50; i++) {
        frequencies(14'195'000 + i, 14'200'000);
        set(radio_agc_subject, i % 3);
        set(radio_antenna_select_subject, i % 2);
    }
    sim_run(50);
    check(s_bottom_fills == 1 || s_bottom_fills == 2, "150 changes at once fill the bottom row " + std::to_string(s_bottom_fills) + " times");

    s_bottom_fills = 0;
    sim_reset_stats();
    for (int i = 0; i < 200; i++) {  // For 1 s
        frequencies(14'195'000 + 10 * i, 14'200'000);
        sim_run(5);
    }
    check(s_bottom_fills <= 31, "a turning knob fills the bottom row " + std::to_string(s_bottom_fills) + " times in 1 s");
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

// The most pixels in one picture
unsigned largest_picture(uint32_t ms) {
    uint64_t largest = 0;
    for (uint32_t i = 0; i < ms; i++) {
        sim_reset_stats();
        sim_run(1);
        largest = std::max(largest, sim_stats.pixels);
    }
    return static_cast<unsigned>(largest);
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

    for (const BottomKey key : {BottomKey::Data, BottomKey::Mode, BottomKey::Band, BottomKey::Split, BottomKey::Xit,
                                BottomKey::Antenna}) {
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

    tap(kOptions[kOut].x, 425);
    check(take_sent() == "AC000;AC;", "OUT is sent");
    set(radio_at_status_subject, 1);  // ARCI's answer: the receive path cannot be set
    open_tuner();
    check_picture("Choose_tuner_out", "the tuner is out");
    tap(kOptions[kIn].x, 425);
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
    run_with_messages(100);
    tap(kOptions[kTune].x, 425);
    check(take_sent().empty(), "TUNE is sent while locked");
    check_picture("Choose_tuner_refused_when_locked", "refused in the strip", "LOCKED");
    run_with_messages(500);
    tap(kClose.x, kClose.y);
    run_with_messages(1500);
    check_picture("Locked", "CLOSE works while locked");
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

    s_bottom_fills = 0;
    set(radio_agc_subject, 3);
    frequencies(14'195'000, 14'200'000);
    run_with_messages(300);
    check(s_bottom_fills == 0, "the row behind the strip is filled");
    tap(kClose.x, kClose.y);
    check(s_bottom_fills > 0, "the row is not filled when the strip closes");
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
        {FunctionKey::NoiseReduction, &radio_nr_subject, 2, "NR2;NR;"},
        {FunctionKey::NoiseBlanker, &radio_nb_subject, 2, "NB2;NB;"},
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
    tap(BottomKey::Antenna);
    check(take_sent() == "AN199;AN;" && lv_subject_get_int(&radio_antenna_select_subject) == 1, "ANT 2 is chosen");
    tap(BottomKey::Antenna);
    check(take_sent() == "AN099;AN;" && lv_subject_get_int(&radio_antenna_select_subject) == 0, "ANT 1 is back");
    tap(BottomKey::Data);
    const std::string data = take_sent();
    check(data.starts_with("DA1;DA;PR;") && data.find("SH;") != std::string::npos, "DATA is sent before the questions about its filter");
    set(radio_data_mode_subject, 0);
    take_sent();
    tap_filter();
    check(take_sent() == "FL2;FL;SH;SL;" && lv_subject_get_int(&radio_filter_subject) == 2, "filter B");
    tap(FunctionKey::Xvtr);
    tap(BottomKey::Mode);
    tap(BottomKey::Band);
    tap(BottomKey::Agc);
    tap_frequency();
    check(take_sent().empty(), "what opens a choice later does nothing yet");

    s_can_send = false;
    const int before = lv_subject_get_int(&radio_preamp_subject);
    tap(FunctionKey::Preamp);
    check(lv_subject_get_int(&radio_preamp_subject) == before, "what could not be sent is not shown");
    s_can_send = true;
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
    tap(FunctionKey::Notch);
    check(take_sent().empty(), "no split on a channel, no notch in FM");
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
    check_picture("SSB_receive", "then the gains are back");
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
    const auto choose = [](ui::MetersAtTop meters) { set(radio_meters_at_top_subject, static_cast<int>(meters)); };
    choose(ui::MetersAtTop::OneLarge);
    check_picture("Large_SSB_receive", "one large meter");
    test_equal_data();
    test_large_changes_are_spread(ui::kWide ? 185'000 : 80'000);  // Less than a strip that opens
    test_moving_meters();
    take_sent();
    tap(ui::top_layout::half::kRightX + 40, 50);
    check(take_sent() == "FL2;FL;SH;SL;", "the filter answers in its other place");
    ssb_again();
    s_settings_opened = 0;
    tap(ui::top_layout::half::kGearX + 10, 20);
    check(s_settings_opened == 1, "the gear answers in its other place");

    set(radio_af_gain_subject, 114);
    set(radio_af_gain_subject, 115);
    check_picture("Large_Turn_AF_gain", "a turned value beside the large meter");
    run_with_messages(2200);
    event(Kind::Tx);
    event(Kind::MainMeter, 24);
    event(Kind::Swr, 4);
    event(Kind::Alc, 15);
    run_with_messages(400);
    check_picture("Large_SSB_transmit", "transmit with the large meter");
    choose(ui::MetersAtTop::Three);
    check_picture("SSB_transmit", "three meters again, on air");
    choose(ui::MetersAtTop::OneLarge);
    event(Kind::Rx);
    event(Kind::MainMeter, 21);
    ssb_again();

    open_tuner();
    check_picture("Large_Choose_tuner", "the strip with the large meter");
    take_sent();
    s_settings_opened = 0;
    tap(ui::top_layout::half::kRightX + 40, 50);
    tap(ui::top_layout::half::kGearX + 10, 20);
    check(take_sent().empty() && s_settings_opened == 0, "the filter and the gear answer behind a strip");
    test_equal_data();
    frequencies(14'195'000, 14'202'300, true);
    check_picture("Large_Choose_tuner_split_pile_up", "split while the strip is open");
    event(Kind::Tx);
    event(Kind::MainMeter, 24);
    event(Kind::Swr, 4);
    event(Kind::Alc, 15);
    run_with_messages(400);
    check_picture("Large_Choose_tuner_split_transmit", "transmit in split while the strip is open");
    frequencies(14'195'000, 14'200'000);
    take_sent();
    tap(kOptions[kTune].x, 425);
    check(take_sent().find("AC") == std::string::npos, "TUNE is sent on air");
    check_picture("Large_Choose_tuner_refused_on_air", "TUNE on air with the large meter", "ON AIR");
    event(Kind::Rx);
    event(Kind::MainMeter, 21);
    run_with_messages(2500);
    set(radio_af_gain_subject, 114);
    set(radio_af_gain_subject, 115);
    check_picture("Large_Choose_tuner_turn_AF_gain", "a turned value while the strip is open");
    run_with_messages(2200);
    choose(ui::MetersAtTop::Three);
    check_picture("Choose_tuner", "three meters while the strip is open");
    choose(ui::MetersAtTop::OneLarge);
    tap(kClose.x, kClose.y);
    check_picture("Large_SSB_receive", "CLOSE with the large meter");
    choose(ui::MetersAtTop::OneLarge);
    event(Kind::Rx);
    event(Kind::MainMeter, 21);
    ssb_again();
    check_picture("Large_SSB_receive", "receive with the large meter");
    s_power = CatPowerReport::Off;
    run_with_messages(2200);
    check_picture("Large_Radio_off", "the radio is off with the large meter");
    s_power = CatPowerReport::On;
    event(Kind::MainMeter, 21);
    run_with_messages(1200);
    event(Kind::MainMeter, 21);
    choose(ui::MetersAtTop::Three);
    ssb_again();
    check_picture("SSB_receive", "three meters again");
}
}  // namespace

// ---- What the firmware has in place of these

esp_err_t uart_write_message(const char *message) {
    if (std::string_view(message) == "UIDE;") {
        s_message = s_message || s_arci_answers;
        return ESP_OK;
    }
    if (!s_can_send) return ESP_FAIL;
    if (std::string_view(message).find("AC111;") != std::string_view::npos) s_tunes_sent++;
    s_sent += message;
    return ESP_OK;
}
void cat_request_transverter_display_refresh(void) {}
void cat_polling_ask_everything(void) { s_asks++; }
void cat_polling_stop_asking(void) {}
bool cat_polling_is_asking(void) { return false; }
bool cat_check_and_reset_activity_flag(void) { return std::exchange(s_message, false); }
CatPowerReport cat_take_power_report() { return std::exchange(s_power, CatPowerReport::None); }
radio::ConsoleMessage cat_take_console_message() { return std::exchange(s_console, {}); }
const radio::MacroStore &macro_library_store(void) { return s_macros; }
lv_subject_t *macro_library_changed_subject(void) { return &s_macros_changed; }
user_settings_t &settings_in_use(void) { return s_settings; }
bool websocket_client_is_connected(void) { return s_switch_connected; }
const char *antenna_get_name(uint8_t id) {
    s_bottom_fills++;
    return id == 1 ? "Triband" : id == 2 ? "Inverted V" : "Fan Dipole";
}
void ui_show_settings(void) { s_settings_opened++; }
void lcd_set_backlight_level(uint8_t level) {
    s_backlight = level;
    if (level > 0) s_last_backlight = level;
}
void lcd_set_backlight_enabled(bool enabled) { s_backlight = enabled ? s_last_backlight : 0; }
uint8_t lcd_get_backlight_level(void) { return s_backlight; }
esp_err_t uart_write_raw(const char *, size_t) { return ESP_OK; }

int main() {
    lv_display_t *display = start_display();
    check(radio_subjects_init() == ESP_OK, "the subjects");
    lv_subject_init_int(&s_macros_changed, 0);
    set(radio_solid_filter_graph_subject, 1);
    s_settings.antenna_switch_enabled = true;
    constexpr const char *kNames[] = {"20M FT8", "10M FT8", "30M CW", "CQ CALL", "TNX 73"};
    for (uint8_t i = 0; i < std::size(kNames); i++) {
        radio::Macro macro = {.id = static_cast<uint8_t>(i + 1)};
        std::snprintf(macro.name, sizeof macro.name, "%s", kNames[i]);
        s_macros.set(macro);
        s_macros.set_place(i + 1, macro.id);
    }
    check(radio_model().start() == ESP_OK, "the model");
    s_screen = main_view_create();
    lv_screen_load(s_screen);
    screensaver_set_timeout(SCREENSAVER_DISABLED);
    check(screensaver_init() == ESP_OK, "the screensaver");
    lv_display_add_event_cb(
        display,
        [](lv_event_t *event) {
            if (s_drawing) return;
            const auto &area = *static_cast<const lv_area_t *>(lv_event_get_param(event));
            if (!in_clock(area.x1, area.y1) || !in_clock(area.x2, area.y2)) s_redrawn++;
        },
        LV_EVENT_INVALIDATE_AREA, nullptr);
    lv_display_add_event_cb(display, [](lv_event_t *) { s_drawing = true; }, LV_EVENT_RENDER_START, nullptr);
    lv_display_add_event_cb(display, [](lv_event_t *) { s_drawing = false; }, LV_EVENT_RENDER_READY, nullptr);

    test_nothing_known();
    test_receive();
    test_equal_data();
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

    check(s_tunes_sent == s_tunes_wanted, "TUNE was sent " + std::to_string(s_tunes_sent) + " times, not " + std::to_string(s_tunes_wanted));

    if (s_failures == 0) std::printf("ok\n");
    return s_failures == 0 ? 0 : 1;
}
