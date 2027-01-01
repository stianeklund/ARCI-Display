// The main screen with the real subjects, RadioModel and touch rules. The messages of the radio are set as the parser
// sets them, the finger is a real one for LVGL, and what the screen sends is recorded.
#pragma once

#include "main_view.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "antenna_control.h"
#include "antenna_link.h"
#include "cat_polling.h"
#include "gfx/lcd_init.h"
#include "macro_library.h"
#include "main_screen/layout.h"
#include "main_screen/top_layout.h"
#include "main_view_parts.h"
#include "model/arci_macros.h"
#include "radio/cat_replies.h"
#include "radio/radio_subject_updater.h"
#include "radio/radio_subjects.h"
#include "radio/settings_knob.h"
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
bool s_hears_power = false;
bool s_asking = false;  // The questions of the start run
CatPowerReport s_power = CatPowerReport::None;
radio::ConsoleMessage s_console;
std::vector<radio::KnobEvent> s_knob;  // The SHIFT/WIDTH knob, the oldest first
std::string s_knob_told;               // UISN, all that ARCI heard. Not in s_sent
int s_asks = 0;  // For all values of the radio
user_settings_t s_settings = {};
int s_saves = 0;  // Asked for. The firmware writes the flash after a second of rest
bool s_switch_connected = true;
int s_switch_asked = 0;  // For this antenna
bool s_switching_allowed = false;
int s_settings_opened = 0;
uint8_t s_backlight = 200, s_last_backlight = 200;

// The macros of ARCI. The display has a store of its own, in macro_library.cpp
radio::MacroStore s_macros;
struct MacroQuestion {
    std::string text;
    uint32_t asked_at;
};
std::vector<MacroQuestion> s_macro_questions;  // Not answered yet
std::string s_macros_asked;                    // All of them
uint32_t s_macro_answer_ms = 20;
std::function<bool(const std::string &)> s_macro_answer_lost = [](const std::string &) { return false; };

bool s_tells_state = true;  // Answers IF;
int s_tunes_sent = 0, s_tunes_wanted = 0;  // AC111; makes the radio transmit

int s_failures = 0;
lv_obj_t *s_screen = nullptr;
int s_redrawn = 0;  // Areas marked to be drawn again, without the clock
int s_redrawn_below = 0;  // Those in the bottom row, where the strips are
bool s_drawing = false;  // LVGL then sends the event of a marked area to ask how to round its strips

void check(bool good, const std::string &what) {
    if (good) return;
    std::printf("FAILED: %s\n", what.c_str());
    s_failures++;
}

std::string take_sent() { return std::exchange(s_sent, {}); }

// ---- Macros of ARCI

void tell_macro(const std::string &answer) { macro_library_post_reply(radio::parse_macro_reply(answer, 103)); }

void take_macro_questions(std::string_view message) {
    s_macros_asked += message;
    for (size_t end; (end = message.find(';')) != message.npos; message.remove_prefix(end + 1)) {
        s_macro_questions.push_back({std::string(message.substr(0, end + 1)), lv_tick_get()});
    }
}

void answer_macro_questions() {
    while (!s_macro_questions.empty() && lv_tick_elaps(s_macro_questions.front().asked_at) >= s_macro_answer_ms) {
        const std::string question = s_macro_questions.front().text;
        s_macro_questions.erase(s_macro_questions.begin());
        if (!s_macro_answer_lost(question)) tell_macro(arci_macro_answer(s_macros, question));
    }
}

void tell_all_macros() {
    tell_macro(arci_macro_answer(s_macros, "MXA;"));
    for (const char *question : {"MXR01;", "MXR02;", "MXR03;", "MXR04;", "MXR05;", "MXR06;", "MXR07;", "MXR08;", "MXR09;", "MXR10;"}) {
        tell_macro(arci_macro_answer(s_macros, question));
    }
}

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

constexpr int kNotAvailable[] = {4, 6};  // Antennas of the switch

void antenna(int active) {
    constexpr const char *kNames[] = {"Triband", "Inverted V", "Fan Dipole", "Vertical",
                                      "DXC", "Inverted L", "Long wire to the north", "Kortb\u00f8lge \u00d8stfold"};
    antenna_system_state_t state = {};
    for (int i = 1; i <= MAX_ANTENNA_RELAYS; i++) {
        state.antennas[i - 1].available = i != kNotAvailable[0] && i != kNotAvailable[1];
        std::snprintf(state.antennas[i - 1].name, ANTENNA_NAME_MAX_LENGTH, "%s", kNames[i - 1]);
    }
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

template <typename Choice>
void choose(lv_subject_t &subject, Choice choice) { set(subject, static_cast<int>(choice)); }
template <typename Choice>
bool chosen(lv_subject_t &subject, Choice choice) { return lv_subject_get_int(&subject) == static_cast<int>(choice); }

bool large_meter() { return chosen(radio_meters_at_top_subject, ui::MetersAtTop::OneLarge); }

// The name of a state with the choices of the user as they are now
std::string with_choices(const char *state) {
    std::string name;
    if (waterfall_shown() == ui::Waterfall::Large) name += "Waterfall_top_";
    if (waterfall_shown() == ui::Waterfall::Small) {
        name += chosen(radio_deck_size_subject, ui::DeckSize::Tall) ? "Waterfall_tall_" : "Waterfall_";
    }
    if (large_meter()) name += "Large_";
    if (chosen(radio_antenna_touch_subject, ui::AntennaTouch::TouchKey)) name += "Antenna_key_";
    if (chosen(radio_second_vfo_shown_subject, ui::SecondVfoShown::Always)) name += "Second_always_";
    if (chosen(radio_key_names_shown_subject, ui::KeyNamesShown::Off)) name += "Names_off_";
    if (chosen(radio_key_names_shown_subject, ui::KeyNamesShown::PressAndHold)) name += "Names_held_";
    if (chosen(radio_key_names_shown_subject, ui::KeyNamesShown::TouchKey)) name += "Touch_key_";
    return name + state;
}

bool in_clock(int x, int y) {
    // On the left there are meters below it
    const bool off = radio_model().link() == radio::LinkMonitor::State::RadioOff;
    const ui::Rect &at = off ? kOffClock : large_meter() ? kClockWithLargeMeter : kClock;
    return x >= px(at.x) && x <= px(at.x + at.w) && y >= px(at.y) && y <= px(at.y + at.h);
}

// The meters have a test of their own: they are the ones of the model here
using Change = std::function<void(MainScreenState &)>;  // Of what states/ has

void check_picture(const char *state, const std::string &what, const char *message = "", const Change &change = {}) {
    run_with_messages(100);
    lv_obj_invalidate(s_screen);
    sim_refresh_us();
    const auto shown = picture();
    const std::string full_state = with_choices(state);
    const std::string file = "main_view_" + full_state + (ui::kWide ? "_1280x720.png" : "_800x480.png");
    sim_save_png(file.c_str());

    ui::MainScreen expected;
    lv_screen_load(expected.create({}));
    MainScreenState data = main_screen_state(full_state.c_str());
    const auto f = radio_model().meter_fractions();
    data.top.meters = {f.signal, f.signal_peak, f.power, f.power_peak, f.alc, f.compression, f.swr, f.high_swr};
    // As is the block beside the filter
    const auto &sent = radio_model().last_transmission();
    const radio::MeterWords power = sent ? radio::power_words(sent->power) : radio::MeterWords{"\xE2\x80\x93"};
    const radio::MeterWords swr = radio::swr_words(sent ? sent->swr : radio::LastTransmission::kNone);
    data.top.beside = {.kind = static_cast<ui::BesideFilter>(lv_subject_get_int(&radio_beside_filter_subject)),
                       .history = radio_model().signal_history(), .power = power.data(), .swr = swr.data()};
    if (change) change(data);
    show_main_screen(expected, data);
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
inline ui::Point place_of(FunctionKey key) { return {middle_of(static_cast<int>(key)), 125}; }
inline ui::Point place_of(BottomKey key) {
    const int number = static_cast<int>(key);
    const auto names = static_cast<ui::KeyNamesShown>(lv_subject_get_int(&radio_key_names_shown_subject));
    const float line = ui::main_layout::line_top(names) + ui::main_layout::kLineHeight / 2;
    // All on the line, SPLIT, RIT and XIT at its right end
    if (ui::has_bottom_line(names, waterfall_shown(), deck_size()) && !ui::has_shift_words(names, waterfall_shown())) {
        constexpr float kEnd = ui::kWidth - 16;
        constexpr float kPlaces[] = {30, 135, 240, kEnd - 215, kEnd - 147, kEnd - 100, ui::kWide ? 460 : 440};
        return {kPlaces[number], line};
    }
    if (names == ui::KeyNamesShown::PressAndHold) {
        constexpr float kStretch = (ui::kWidth - 32) / 768;
        constexpr ui::Point kPlaces[] = {{30, 395},  {16 + 135 * kStretch, 395}, {16 + 250 * kStretch, 395}, {40, 312},
                                         {155, 312}, {207, 312},                   {16 + 430 * kStretch, 395}};
        return kPlaces[number];
    }
    constexpr int kColumns[] = {0, 2, 3, 6, 7, 8, 4};
    return {middle_of(kColumns[number]), 405};
}
template <typename Key>
void tap(Key key) {
    tap(place_of(key).x, place_of(key).y);
}
inline void tap_filter() { tap(ui::top_layout::kFilterX + 40, 50); }
inline void tap_gear() { tap(large_meter() ? ui::top_layout::half::kGearX + 10 : ui::kWidth - 20, 20); }
inline void tap_frequency() { tap(ui::kWidth / 2, 220); }

constexpr ui::Point kClose = {ui::kWidth - 50, 440};
// DATA stands in the strip of the mode: opens it, taps the key, closes it, and gives what the tap sent
inline std::string switch_data() {
    constexpr ui::Point kDataKey = {ui::kWidth - 180, 425};
    tap(BottomKey::Mode);
    run_with_messages(500);
    take_sent();
    tap(kDataKey.x, kDataKey.y);
    std::string sent = take_sent();
    tap(kClose.x, kClose.y);
    return sent;
}
inline void finger(bool down, ui::Point at, uint32_t ms) {
    sim_touch(down, px(at.x), px(at.y));
    sim_run(ms);
}
// The most pixels in one picture
inline unsigned largest_picture(uint32_t ms) {
    uint64_t largest = 0;
    for (uint32_t i = 0; i < ms; i++) {
        sim_reset_stats();
        sim_run(1);
        largest = std::max(largest, sim_stats.pixels);
    }
    return static_cast<unsigned>(largest);
}

// Before every test
void start() {
    lv_display_t *display = start_display();
    check(radio_subjects_init() == ESP_OK, "the subjects");
    set(radio_solid_filter_graph_subject, 1);
    s_settings.antenna_switch_enabled = true;
    // Places 7 to 12 are F1 to F6 held
    constexpr const char *kNames[] = {"20M FT8", "10M FT8", "30M CW", "CQ CALL", "TNX 73", nullptr, "40M FT8", nullptr, "20M CW", "CQ CONTEST"};
    for (uint8_t i = 0; i < std::size(kNames); i++) {
        if (kNames[i] == nullptr) continue;
        const bool calls = i == 3 || i == 4 || i == 9;
        radio::Macro macro = {.id = static_cast<uint8_t>(i + 1)};
        std::snprintf(macro.name, sizeof macro.name, "%s", kNames[i]);
        std::snprintf(macro.command, sizeof macro.command, "%s", calls ? "MD3|KY CQ CQ DE" : "FA00014074000|MD2|DA1");
        s_macros.set(macro);
        s_macros.set_place(i + 1, macro.id);
    }
    check(macro_library_init() == ESP_OK, "the macros");
    tell_all_macros();
    lv_timer_create([](lv_timer_t *) { answer_macro_questions(); }, 5, nullptr);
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
            if (area.y1 >= px(ui::main_layout::kBottomRowY)) s_redrawn_below++;
        },
        LV_EVENT_INVALIDATE_AREA, nullptr);
    lv_display_add_event_cb(display, [](lv_event_t *) { s_drawing = true; }, LV_EVENT_RENDER_START, nullptr);
    lv_display_add_event_cb(display, [](lv_event_t *) { s_drawing = false; }, LV_EVENT_RENDER_READY, nullptr);
}

// The start is over: nothing is asked any more
inline void start_receiving() {
    start();
    s_power = CatPowerReport::On;
    event(Kind::MainMeter, 21);
    run_with_messages(15'000);
    s_hears_power = true;
    ssb_again();
    check_picture("SSB_receive", "the start");
}

int result() {
    check(s_tunes_sent == s_tunes_wanted, "TUNE was sent " + std::to_string(s_tunes_sent) + " times, not " + std::to_string(s_tunes_wanted));
    std::printf(s_failures == 0 ? "all good\n" : "%d failures\n", s_failures);
    return s_failures == 0 ? 0 : 1;
}

}  // namespace

// ---- What the firmware has in place of these

esp_err_t uart_write_message(const char *message) {
    if (std::string_view(message) == "UIDE;") {
        s_message = s_message || s_arci_answers;
        return ESP_OK;
    }
    if (std::string_view(message) == "IF;" && !radio_model().transmit().transmitting()) {
        if (s_arci_answers && s_tells_state) event(Kind::If, 0);
        return ESP_OK;
    }
    if (!s_can_send) return ESP_FAIL;
    if (std::string_view(message).starts_with("UISN")) {
        s_knob_told += message;
        return ESP_OK;
    }
    if (std::string_view(message).starts_with("MXA;") || std::string_view(message).starts_with("MXR")) {
        take_macro_questions(message);
        return ESP_OK;
    }
    if (std::string_view(message) == "PS;" && s_hears_power) return ESP_OK;  // Asked again and again
    if (std::string_view(message).find("AC111;") != std::string_view::npos) s_tunes_sent++;
    s_sent += message;
    return ESP_OK;
}
cat_ai_mode_t cat_polling_get_ai_mode(void) { return AI_MODE_ON; }
void cat_polling_ask_everything(void) { s_asks++; }
void cat_polling_stop_asking(void) {}
bool cat_polling_is_asking(void) { return s_asking; }
#ifndef WITH_CAT_PARSER  // The real parser has these itself
void cat_request_transverter_display_refresh(void) {}
bool cat_check_and_reset_activity_flag(void) { return std::exchange(s_message, false); }
CatPowerReport cat_take_power_report() { return std::exchange(s_power, CatPowerReport::None); }
radio::ConsoleMessage cat_take_console_message() { return std::exchange(s_console, {}); }
radio::KnobEvent cat_take_knob_event() {
    if (s_knob.empty()) return {};
    const radio::KnobEvent event = s_knob.front();
    s_knob.erase(s_knob.begin());
    return event;
}
#endif
bool radio_subject_set_pointer_async(lv_subject_t *subject, const void *data, size_t size) {
    std::memcpy(const_cast<void *>(lv_subject_get_pointer(subject)), data, size);
    lv_subject_notify(subject);
    return true;
}
user_settings_t &settings_in_use(void) { return s_settings; }
void settings_in_use_save(void) { s_saves++; }
bool websocket_client_is_connected(void) { return s_switch_connected; }
void antenna_link_select(uint8_t antenna) { s_switch_asked = antenna; }
void antenna_link_allow_switching(bool allowed) { s_switching_allowed = allowed; }
void ui_show_settings(void) { s_settings_opened++; }
void lcd_set_backlight_level(uint8_t level) {
    s_backlight = level;
    if (level > 0) s_last_backlight = level;
}
void lcd_set_backlight_enabled(bool enabled) { s_backlight = enabled ? s_last_backlight : 0; }
uint8_t lcd_get_backlight_level(void) { return s_backlight; }
esp_err_t uart_write_raw(const char *, size_t) { return ESP_OK; }
