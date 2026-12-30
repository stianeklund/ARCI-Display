// The listening filter on the main screen: the key LISTEN, the pictures, the knob of ARCI and a finger, on a made-up radio
// that takes what is set. Built as the firmware with the client of a radio unit. The rules themselves are in
// test/radio/test_listening_filter.cpp. The pictures are saved as listen_<name>_<size>.png.
#include "model/made_up_sound_scope.h"
#include "model/main_view_filter_bench.h"
#include "remote/remote_client.h"

#include <cstdlib>
#include <optional>

namespace {

using Kn = radio::KnobEvent::Kind;

ui::RemoteStatus s_remote = {.state = ui::RemoteState::Connected};
lv_subject_t s_remote_subject;
std::optional<std::pair<int, int>> s_speaker;  // The filter in the sound of the display
std::string s_radio_got;                       // All that reached the radio

constexpr float kKeyY = ui::main_layout::kBottomRowY + 72;
constexpr ui::Point kListen = {LargeFilterLayout::kListenX + LargeFilterLayout::kListenWidth / 2, kKeyY};

void tell_remote(ui::RemoteState state) {
    s_remote = {.state = state};
    lv_subject_notify(&s_remote_subject);
    run_with_messages(500);
}

// The radio has what is set, and tells it
void radio_takes() {
    const std::string sent = take_sent();
    s_radio_got += sent;
    for (const std::string &message : split_up(sent)) {
        if (message.size() == 3) continue;  // A question
        const std::string name = message.substr(0, 2);
        const int number = std::atoi(message.c_str() + (name == "IS" ? 3 : 2));
        if (name == "SH") set(radio_sh_filter_subject, number);
        if (name == "SL") set(radio_sl_filter_subject, number);
        if (name == "FW") set(radio_cw_bandwidth_subject, number);
        if (name == "IS") set(radio_cw_shift_hz_subject, number);
    }
}

std::string take_got() { return std::exchange(s_radio_got, {}); }
std::string take_told() { return std::exchange(s_knob_told, {}); }
int value(lv_subject_t &subject) { return lv_subject_get_int(&subject); }

void check_speaker(int low_hz, int high_hz, const std::string &what) {
    const std::string now = s_speaker ? std::to_string(s_speaker->first) + "-" + std::to_string(s_speaker->second) : "off";
    check(s_speaker && *s_speaker == std::pair(low_hz, high_hz),
          what + ": the speaker has " + now + ", not " + std::to_string(low_hz) + "-" + std::to_string(high_hz));
}

void check_ssb_radio(int sh, int sl, const std::string &what) {
    check(value(radio_sh_filter_subject) == sh && value(radio_sl_filter_subject) == sl,
          what + ": the radio has SH" + std::to_string(value(radio_sh_filter_subject)) + " SL" +
              std::to_string(value(radio_sl_filter_subject)));
}

void check_cw_radio(int width, int shift, const std::string &what) {
    check(value(radio_cw_bandwidth_subject) == width && value(radio_cw_shift_hz_subject) == shift,
          what + ": the radio has FW" + std::to_string(value(radio_cw_bandwidth_subject)) + " IS" +
              std::to_string(value(radio_cw_shift_hz_subject)));
}

// What was drawn bit by bit is what a whole new picture shows
void check_repainted(const std::string &what) {
    const auto shown = picture();
    lv_obj_invalidate(s_screen);
    sim_refresh_us();
    const auto whole = picture();
    int wrong = 0;
    for (int y = 0; y < ui::kScreenHeightPx; y++) {
        for (int x = 0; x < ui::kScreenWidthPx; x++) {
            const size_t at = static_cast<size_t>(y) * ui::kScreenWidthPx + x;
            wrong += shown[at] != whole[at] && !in_clock(x, y);
        }
    }
    check(wrong == 0, what + ": " + std::to_string(wrong) + " pixels were not drawn again");
}

void save(const char *name) {
    const std::string what = name;
    sim_run(50);
    check_repainted(what);
    sim_save_png(("listen_" + what + (ui::kWide ? "_1280x720.png" : "_800x480.png")).c_str());
}

// The knob, one event and the time after it
void knob(Kn kind, int clicks = 0) {
    s_knob.push_back({.kind = kind, .clicks = static_cast<int8_t>(clicks), .at_ms = lv_tick_get()});
    run_with_messages(300);
}

void tap_listen() {
    touch(kListen);
    run_with_messages(2500);
}

void leave_knob_form() { run_with_messages(5500); }

void test_off() {
    take_got();
    open_filter();
    run_with_messages(500);
    check(s_speaker == std::nullopt, "no filter of the display at first");
    save("strip_off_ssb");
}

void test_on_ssb() {
    take_told();
    take_got();
    tap_listen();
    check_speaker(200, 2800, "switched on");
    check_ssb_radio(11, 0, "switched on: the radio is opened");
    check(take_got().find("SL00;SH11;") != std::string::npos, "the commands that open the radio");
    check(take_told().starts_with("UISN3;"), "ARCI is told that the knob is for the listening filter");
    check(s_settings.listening.on == 1 && s_saves > 0, "it is kept");
    save("strip_on_ssb");

    run_with_messages(4100);
    const std::string told = take_told();
    check(told == "UISN3;UISN3;", "told again every 2 s: " + told);
}

// The setting of the view reaches the radio when the settings are closed, also with nothing else to draw
void test_view() {
    for (const auto &[view, sh] : {std::pair{ui::ListenView::Wide, 13}, std::pair{ui::ListenView::Voice, 11}}) {
        s_settings.listen_view = view;
        main_view_settings_closed();
        run_with_messages(3000);
        check_ssb_radio(sh, 0, "the view is changed");
        check_speaker(200, 2800, "and what is heard stays");
    }
    take_told();
    take_got();
}

void test_knob_in_strip() {
    take_got();
    knob(Kn::Width, 3);
    knob(Kn::Shift, -4);
    check_speaker(350, 2600, "the knob turns the cuts, 50 Hz a click");
    check_ssb_radio(11, 0, "and not the radio's");
    const std::string got = take_got();
    check(got.empty(), "nothing is sent to the radio: " + got);
    save("strip_on_ssb_turned");

    // A finger pulls the low line 500 Hz up
    constexpr float kLeft = LargeFilterLayout::kListenX + LargeFilterLayout::kListenWidth + 16;
    constexpr float kRight = ui::kWidth - 132, kPerHz = (kRight - kLeft) / 3600;
    const float x = kLeft + 350 * kPerHz;
    finger(true, {x, kRulerY}, 200);
    slide(x, x + 500 * kPerHz, 500);
    finger(false, {x + 500 * kPerHz, kRulerY}, 500);
    check_speaker(850, 2600, "a finger pulls the low cut");
    check_ssb_radio(11, 0, "the radio keeps its filter under a finger");
    check(take_got().empty(), "nothing is sent for the finger");
    check_repainted("after the finger");
}

void test_knob_on_main_screen() {
    take_told();
    leave_knob_form();
    close_strip();
    const std::string told = take_told();
    check(told.find("UISN0;") == std::string::npos && told.find("UISN3;") != std::string::npos,
          "closing the strip leaves the knob here: " + told);
    knob(Kn::Width, -10);
    check_speaker(350, 2600, "without a strip the knob turns it too");
    check(large_filter_open() && !strip_open(), "the large filter shows what is turned");
    save("knob_turning_ssb");
    knob(Kn::Hold);
    check_speaker(300, 2700, "held: the usual filter");
    save("knob_held_ssb");
    leave_knob_form();
    check(!large_filter_open(), "the large filter goes again");
}

void test_top_panel() {
    save("top_three_meters");
    choose(radio_meters_at_top_subject, ui::MetersAtTop::OneLarge);
    run_with_messages(1000);
    save("top_large_meter");
    choose(radio_meters_at_top_subject, ui::MetersAtTop::Three);
    choose(radio_waterfall_subject, ui::Waterfall::Large);
    run_with_messages(1000);
    save("top_waterfall_large");
    choose(radio_meters_at_top_subject, ui::MetersAtTop::OneLarge);
    run_with_messages(1000);
    save("top_waterfall_large_one_meter");
    choose(radio_meters_at_top_subject, ui::MetersAtTop::Three);
    knob(Kn::Shift, 2);
    save("knob_turning_waterfall_large");
    knob(Kn::Shift, -2);
    leave_knob_form();
    choose(radio_waterfall_subject, ui::Waterfall::Off);
    run_with_messages(1000);
}

// The settings and the strips have the knob while they are open
void test_knob_elsewhere() {
    take_told();
    tap_gear();
    run_with_messages(4500);
    check(s_settings_opened == 1, "the settings are opened");
    check(take_told().empty(), "the settings tell ARCI themselves");
    s_knob.push_back({.kind = Kn::Width, .clicks = 5, .at_ms = lv_tick_get()});
    main_view_settings_closed();
    const std::string told = take_told();
    check(told == "UISN3;", "after the settings the knob is here again at once: " + told);
    run_with_messages(300);
    check_speaker(300, 2700, "what was turned before does not count");

    tap(BottomKey::Agc);
    run_with_messages(500);
    check(take_told().starts_with("UISN2;"), "a strip takes the knob");
    close_strip();
    const std::string after = take_told();
    check(after.find("UISN0;") == std::string::npos && after.ends_with("UISN3;"), "and gives it back: " + after);
}

void test_not_now() {
    take_got();
    set(radio_lock_subject, 1);
    run_with_messages(300);
    knob(Kn::Width, 4);
    check_speaker(300, 2700, "locked: the knob changes nothing");
    check(!large_filter_open(), "and shows nothing");
    set(radio_lock_subject, 0);
    run_with_messages(500);

    open_filter();
    event(Kind::Tx);
    run_with_messages(300);
    take_got();
    tap_listen();
    check(s_settings.listening.on == 1, "on the air the key does nothing");
    knob(Kn::Width, 4);
    check_speaker(300, 2700, "on the air the knob changes nothing");
    check(take_got().find("SL") == std::string::npos, "on the air nothing is set");
    event(Kind::Rx);
    run_with_messages(500);
    close_strip();
}

void test_off_again() {
    open_filter();
    take_told();
    take_got();
    tap_listen();
    // 300 is SL04. 2700 lies between two steps of the high cut and gets the lower one, 2600
    check_ssb_radio(8, 4, "switched off: the radio gets the edges");
    check(s_speaker == std::nullopt, "and the display's filter goes");
    check(s_settings.listening.on == 0, "off is kept");
    const std::string told = take_told();
    check(told.find("UISN0;") != std::string::npos && !told.ends_with("UISN3;"), "the knob is the radio's: " + told);
    save("strip_off_again_ssb");
    close_strip();
}

void test_cw() {
    in_cw();
    open_filter();
    save("strip_off_cw");
    tap_listen();
    check_speaker(450, 950, "CW: the radio's filter is the one to listen with");
    check_cw_radio(2500, 700, "CW: the radio is opened at the pitch");
    save("strip_on_cw");
    knob(Kn::Width, -1);
    knob(Kn::Shift, 5);
    check_speaker(550, 950, "CW: WIDTH is the width, SHIFT the center");
    check_cw_radio(2500, 700, "CW: the radio stays");
    save("strip_on_cw_turned");
    leave_knob_form();
    close_strip();
    save("top_cw");
    knob(Kn::Width, -2);
    save("knob_turning_cw");
    leave_knob_form();

    set(radio_notch_subject, 2);
    set(radio_notch_freq_subject, 40);
    run_with_messages(1500);
    open_notch();
    save("strip_notch_on_cw");
    close_strip();
    set(radio_notch_subject, 0);
    run_with_messages(500);

    // Back in SSB: the place there is off, as the switch is one for all, and on
    take_got();
    out_of_cw();
    run_with_messages(2500);
    check_speaker(300, 2700, "SSB again: its own edges");
    check_ssb_radio(11, 0, "SSB again: opened, as the mode was entered while on");
    check(!large_filter_open(), "no value of the radio shows up as turned");
}

void test_call_lost() {
    take_told();
    tell_remote(ui::RemoteState::Off);
    run_with_messages(2500);
    check(s_speaker == std::nullopt, "without the call no filter of the display");
    check_ssb_radio(8, 4, "without the call the radio gets its filter back");
    check(s_settings.listening.on == 1, "and it stays on");
    check(take_told().find("UISN0;") != std::string::npos, "the knob is the radio's");
    open_filter();
    save("strip_no_call");
    touch(kListen);
    run_with_messages(500);
    check(s_settings.listening.on == 1, "without the call there is no key");
    close_strip();
    tell_remote(ui::RemoteState::Connected);
    run_with_messages(2500);
    check_speaker(300, 2700, "the call is up again");
    check_ssb_radio(11, 0, "and the radio is opened");
}

void test_fm_has_none() {
    set(radio_mode_subject, 4);
    run_with_messages(2500);
    check(s_speaker == std::nullopt, "FM has no listening filter");
    open_filter();
    save("strip_fm");
    close_strip();
    set(radio_mode_subject, 2);
    run_with_messages(2500);
    check_speaker(300, 2700, "SSB again");
}

// The curve of the sound is told what is heard. Turning the listening filter draws no line of the radio's filter
void check_curve_told(int low_hz, int high_hz, const std::string &what) {
    const sound_scope::Look &look = scope.look;
    check(look.heard_low_hz == low_hz && look.heard_high_hz == high_hz,
          what + ": the curve is told " + std::to_string(look.heard_low_hz) + "-" + std::to_string(look.heard_high_hz));
    check(look.line_low_hz == -1 && look.line_high_hz == -1, what + ": no line of the radio's filter");
}

void test_curve() {
    choose(radio_waterfall_subject, ui::Waterfall::Small);
    run_with_messages(1000);
    check(scope.ticks > 0, "the picture of the sound runs");
    check_curve_told(300, 2700, "while listening");
    knob(Kn::Width, 4);
    check_curve_told(500, 2700, "at once after the knob");
    // With WIDE for both, nothing is heard through the filter and nothing is gray
    choose(radio_listen_speaker_subject, ui::ListenSound::Wide);
    run_with_messages(500);
    check_curve_told(-1, -1, "WIDE in the speaker and over USB");
    choose(radio_listen_usb_subject, ui::ListenSound::Filtered);
    run_with_messages(500);
    check_curve_told(500, 2700, "FILTERED over USB alone");
    choose(radio_listen_speaker_subject, ui::ListenSound::Filtered);
    run_with_messages(500);
    check_curve_told(500, 2700, "FILTERED for both");
    choose(radio_listen_usb_subject, ui::ListenSound::Wide);
    run_with_messages(500);
    check_curve_told(500, 2700, "as it comes: the speaker alone");
    leave_knob_form();
    open_filter();
    tap_listen();
    close_strip();
    run_with_messages(2500);
    check_curve_told(-1, -1, "switched off");
    choose(radio_waterfall_subject, ui::Waterfall::Off);
    run_with_messages(1000);
}

}  // namespace

int main() {
    lv_subject_init_pointer(&s_remote_subject, &s_remote);
    start_receiving();
    lv_timer_create([](lv_timer_t *) { radio_takes(); }, 5, nullptr);
    test_off();
    test_on_ssb();
    test_view();
    test_knob_in_strip();
    test_knob_on_main_screen();
    test_top_panel();
    test_knob_elsewhere();
    test_not_now();
    test_off_again();
    test_cw();
    test_call_lost();
    test_fm_has_none();
    test_curve();
    return result();
}

void remote_observe(lv_observer_cb_t callback, lv_obj_t *owner) {
    lv_subject_add_observer_obj(&s_remote_subject, callback, owner, nullptr);
}
ui::RemoteStatus remote_status() { return s_remote; }
void remote_follow_arci(bool, bool) {}
void remote_listen(uint16_t low_hz, uint16_t high_hz) { s_speaker = {low_hz, high_hz}; }
void remote_listen_off() { s_speaker.reset(); }
bool cat_take_arci_started(void) { return false; }
