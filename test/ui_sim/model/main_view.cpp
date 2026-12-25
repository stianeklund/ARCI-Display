// The main screen with the real subjects, RadioModel and touch rules. The messages of the radio are set as the parser
// sets them, and the result is compared with the same screen filled by hand from states/.
#include "main_view.h"

#include <algorithm>
#include <cstdio>
#include <string>
#include <string_view>
#include <utility>

#include "antenna_control.h"
#include "macro_library.h"
#include "main_screen/layout.h"
#include "main_screen/top_layout.h"
#include "main_view_parts.h"
#include "radio/radio_subjects.h"
#include "radio_model.h"
#include "screen.h"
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
user_settings_t s_settings = {};
bool s_switch_connected = true;
int s_bottom_fills = 0;  // The name of the antenna is read once each time the bottom row is filled
int s_settings_opened = 0;
radio::MacroStore s_macros;
lv_subject_t s_macros_changed;

int s_failures = 0;
lv_obj_t *s_screen = nullptr;
int s_redrawn = 0;  // Areas marked to be drawn again, without the clock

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
         radio::VfoState{.a_hz = a, .b_hz = b, .transmit = split ? radio::Vfo::B : radio::Vfo::A, .split = split});
}

void antenna(int active) {
    antenna_system_state_t state = {};
    state.active_antenna = static_cast<uint8_t>(active);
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

constexpr ui::Rect kClocks[] = {{ui::top_layout::kRightX + 60, 10, 100, 34}, {ui::main_layout::kMargin, 10, 100, 34}};

bool in_clock(int x, int y) {
    // On the left it is only there with the radio off. The meters are below it
    const size_t clock = radio_model().link() == radio::LinkMonitor::State::RadioOff ? 1 : 0;
    const ui::Rect &at = kClocks[clock];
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
    expected.show_field(field_state(state));
    expected.show_functions(function_row_state(state));
    expected.show_bottom(bottom_row_state(state));
    expected.show_key_names(key_names_state(state));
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

// ---- Tests

void test_nothing_known() {
    sim_run(500);
    check(radio_state() == ui::RadioState::NoLink, "before the first message it looks as without a link");
    tap(FunctionKey::Preamp);
    tap(BottomKey::Split);
    check(take_sent().empty(), "without a link nothing is sent");
    tap_gear();
    check(std::exchange(s_settings_opened, 0) == 1, "the settings open without a link");

    run_with_messages(1200);
    take_sent();
    check(radio_state() == ui::RadioState::Receive, "the first message shows the screen");
    sim_save_png(ui::kWide ? "main_view_unknown_1280x720.png" : "main_view_unknown_800x480.png");
    tap(FunctionKey::Preamp);
    check(take_sent() == "PA;", "a value that is not known is asked, not changed");
    tap(BottomKey::Split);
    check(take_sent() == "FR;FT;", "the split is asked too");
    tap(BottomKey::Data);
    tap(FunctionKey::Notch);
    check(take_sent().empty(), "without a mode DATA and NOTCH do nothing");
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
    check(take_sent().empty(), "a tap on AT never sends anything: its command transmits");
    event(Kind::Tuner, 1);
    event(Kind::TxTune);
    event(Kind::MainMeter, 6);
    run_with_messages(300);
    check_picture("Tuning", "the tuner works");
    event(Kind::Tuner, 0);
    event(Kind::Rx);
    ssb_again();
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
                         .transmit = radio::Vfo::Memory, .memory_channel = 12});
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
    s_arci_answers = false;
    s_message = false;
    sim_run(40'000);
    check(radio_state() == ui::RadioState::NoLink, "the link is lost");
    take_sent();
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
    s_power = CatPowerReport::On;
    event(Kind::MainMeter, 21);
    run_with_messages(1200);
    event(Kind::MainMeter, 21);
    ssb_again();
    check_picture("SSB_receive", "the radio is on again");
}
}  // namespace

// ---- What the firmware has in place of these

esp_err_t uart_write_message(const char *message) {
    if (std::string_view(message) == "UIDE;") {
        s_message = s_message || s_arci_answers;
        return ESP_OK;
    }
    if (!s_can_send) return ESP_FAIL;
    s_sent += message;
    return ESP_OK;
}
void cat_request_transverter_display_refresh(void) {}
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
    lv_display_add_event_cb(
        display,
        [](lv_event_t *event) {
            const auto &area = *static_cast<const lv_area_t *>(lv_event_get_param(event));
            if (!in_clock(area.x1, area.y1) || !in_clock(area.x2, area.y2)) s_redrawn++;
        },
        LV_EVENT_INVALIDATE_AREA, nullptr);

    test_nothing_known();
    test_receive();
    test_equal_data();
    test_one_update_for_many_values();
    test_transmit();
    test_tuning();
    test_split();
    test_keys_show_at_once();
    test_cw_with_rit();
    test_memory_channel();
    test_locked();
    test_gains();
    test_antenna_switch();
    test_link_lost();
    test_radio_off();

    if (s_failures == 0) std::printf("ok\n");
    return s_failures == 0 ? 0 : 1;
}
