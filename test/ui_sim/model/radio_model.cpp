// RadioModel with the real subjects, units and LVGL timers. Only the parser and the sending of commands are replaced.
#include "radio_model.h"

#include <algorithm>
#include <cstdio>
#include <string>
#include <string_view>
#include <utility>

#include "cat_parser.h"
#include "cat_polling.h"
#include "radio/radio_subjects.h"
#include "sim.h"
#include "uart.h"

namespace {
using radio::RadioEvent;
using Kind = RadioEvent::Kind;
using Part = RadioModel::Part;
using Link = radio::LinkMonitor::State;

// The other side of the model
std::string s_sent;
bool s_message = false;
bool s_arci_answers = true;  // False: the cable is lost
int s_link_questions = 0;   // UIDE;
bool s_tells_state = true;  // Answers IF;
int s_state_questions = 0;  // IF; on receive
cat_ai_mode_t s_ai_mode = AI_MODE_ON;
CatPowerReport s_power = CatPowerReport::None;
radio::ConsoleMessage s_console;
int s_asks = 0;         // For all values of the radio
bool s_asking = false;

int s_failures = 0;
int s_notified[static_cast<size_t>(Part::Count)] = {};

void check(bool good, const char *what) {
    if (good) return;
    std::printf("FAILED: %s\n", what);
    s_failures++;
}

std::string take_sent() { return std::exchange(s_sent, {}); }

int count(const std::string &text, const char *command) {
    int found = 0;
    for (size_t at = text.find(command); at != std::string::npos; at = text.find(command, at + 1)) found++;
    return found;
}

int take_notified(Part part) { return std::exchange(s_notified[static_cast<size_t>(part)], 0); }

// As the queue does: fill the buffer of the subject, then tell its observers
template <typename T>
void post(lv_subject_t &subject, const T &value) {
    *static_cast<T *>(const_cast<void *>(lv_subject_get_pointer(&subject))) = value;
    lv_subject_notify(&subject);
}

void event(Kind kind, int value = 0) { post(radio_event_subject, RadioEvent{kind, static_cast<uint8_t>(value)}); }

void console(const char *text) { s_console = radio::parse_console_message(text); }

// Any message of the radio, each second
void run_with_messages(uint32_t seconds) {
    for (uint32_t i = 0; i < seconds; i++) {
        s_message = true;
        sim_run(1000);
    }
}

RadioModel &model() { return radio_model(); }

void stop_transmitting() {
    event(Kind::Rx);
    run_with_messages(3);
    take_sent();
}

void test_first_state_reaches_a_screen() {
    for (size_t part = 0; part < static_cast<size_t>(Part::Count); part++) {
        check(s_notified[part] == 1, "an observer is called once when it is added");
        s_notified[part] = 0;
    }
    check(model().link() == Link::Unknown, "the link is not known at the start");
    check(!model().transmit().transmitting(), "the start is receive");
    check(model().start() == ESP_OK, "a second start is no error");
}

// The radio says that it is on, and is asked for all of its values
void switch_on() {
    s_power = CatPowerReport::On;
    run_with_messages(2);
    check(s_asking && std::exchange(s_asks, 0) == 1, "PS1 starts the questions for all values");
    run_with_messages(11);
    check(std::exchange(s_asks, 0) == 1, "they are asked a second time");
    take_sent();
}

void test_questions_at_the_start() {
    run_with_messages(7);
    check(take_sent() == "PS;PS;PS;", "the power is asked until the radio answers");
    check(s_asks == 0, "nothing else is asked before that");
    switch_on();
    s_power = CatPowerReport::On;
    run_with_messages(20);
    check(s_asks == 0 && take_sent().empty(), "another PS1 asks nothing");
}

void test_meter_on_receive() {
    event(Kind::MainMeter, 12);
    sim_run(3000);
    check(model().meter_dots().signal_or_power == 12, "the S meter reaches its value");
    take_notified(Part::Meters);
    sim_run(3000);
    check(take_notified(Part::Meters) == 0, "a meter that stands still tells nothing");
}

void test_equal_values_in_two_transmissions() {
    for (int i = 0; i < 2; i++) {
        event(Kind::Tx);
        check(model().transmit().transmitting(), "TX starts a transmission");
        check(lv_subject_get_int(&radio_tx_status_subject) == 1, "the screensaver sees the transmission");
        check(model().meter_dots().signal_or_power == 0, "a transmission starts from zero");
        event(Kind::MainMeter, 20);
        event(Kind::Swr, 9);
        event(Kind::Alc, 14);
        event(Kind::Compression, 6);
        sim_run(2000);
        const auto dots = model().meter_dots();
        check(dots.signal_or_power == 20 && dots.swr == 9 && dots.alc == 14 && dots.compression == 6,
              "the same values are shown in each transmission");
        event(Kind::Rx);
        event(Kind::MainMeter, 5);
        sim_run(3000);
        const auto after = model().meter_dots();
        check(after.signal_or_power == 5, "the S meter is back after the transmission");
        check(after.swr == 0 && after.alc == 0 && after.compression == 0, "the transmit meters are empty on receive");
        check(lv_subject_get_int(&radio_tx_status_subject) == 0, "the screensaver sees the end");
    }
    take_sent();
}

// The two things the main screen keeps beside the filter
void test_history_and_last_transmission() {
    event(Kind::MainMeter, 20);
    take_notified(Part::SignalHistory);
    sim_run(3000);
    check(model().signal_history().back() == 20, "a meter that stands still stays in the history");
    check(take_notified(Part::SignalHistory) > 0, "a new second is told");
    run_with_messages(60);
    take_notified(Part::SignalHistory);
    run_with_messages(3);
    check(take_notified(Part::SignalHistory) == 0, "a history that does not change tells nothing");

    event(Kind::Tx);
    check(model().signal_history().back() == radio::SignalHistory::kEmpty, "a transmission leaves a gap");
    event(Kind::MainMeter, 15);
    event(Kind::Swr, 6);
    sim_run(1000);
    event(Kind::Rx);
    const auto &last = model().last_transmission();
    check(last && last->power == 15 && last->swr == 6, "power and SWR of a transmission are kept");
    stop_transmitting();

    event(Kind::Tuner, 1);
    event(Kind::TxTune);
    event(Kind::MainMeter, 8);
    event(Kind::Swr, 20);
    sim_run(1000);
    event(Kind::Swr, 4);
    sim_run(1000);
    event(Kind::Rx);
    event(Kind::Tuner, 0);
    check(last && last->power == 8 && last->swr == 4, "with the tuner the SWR at the end of its run is kept");
    stop_transmitting();
}

void test_late_samples_after_the_end() {
    event(Kind::Tx);
    event(Kind::Swr, 9);
    sim_run(1000);
    event(Kind::Rx);
    event(Kind::Swr, 9);
    sim_run(1000);
    check(model().meter_dots().swr == 0, "SWR after the end is not shown");
    stop_transmitting();
}

void test_long_transmission() {
    event(Kind::Tx);
    take_notified(Part::Transmit);
    std::string sent;
    for (int i = 0; i < 60; i++) {
        run_with_messages(1);
        const std::string now_sent = take_sent();
        if (count(now_sent, "IF;")) event(Kind::If, 1);
        sent += now_sent;
        check(model().transmit().transmitting(), "a transmission of 60 s stays on the screen");
    }
    check(count(sent, "IF;") == 5 || count(sent, "IF;") == 6, "IF; is asked every 10 s");
    check(count(sent, "RM;") == 1 && count(sent, "SM0;") == 1, "the meters are asked once");
    check(take_notified(Part::Transmit) == 0, "a confirmation is not a change");
    event(Kind::If, 0);
    check(!model().transmit().transmitting(), "IF with receive ends the transmission");
    run_with_messages(30);
    check(take_sent().empty(), "nothing is asked on receive");
}

void test_lost_end() {
    event(Kind::Tx);
    run_with_messages(40);
    check(!model().transmit().transmitting(), "a transmission nobody confirms ends");
    stop_transmitting();
}

void test_short_transmission() {
    event(Kind::Tx);
    sim_run(400);
    event(Kind::Rx);
    sim_run(5000);
    check(take_sent().empty(), "a short transmission asks nothing");
}

void test_tuner() {
    take_notified(Part::Transmit);
    event(Kind::Tuner, 1);
    event(Kind::TxTune);
    check(model().transmit().tuner_active() && model().transmit().tune_carrier(), "the tuner works");
    check(take_notified(Part::Transmit) == 2, "both changes are told");
    event(Kind::Tuner, 0);
    stop_transmitting();
}

void test_link() {
    run_with_messages(2);
    check(model().link() == Link::Connected, "a message connects");
    event(Kind::MainMeter, 15);
    event(Kind::MainMeter, 15);
    sim_run(3000);
    take_notified(Part::Link);
    s_link_questions = 0;
    sim_run(300'000);
    check(model().link() == Link::Connected && take_notified(Part::Link) == 0, "a quiet radio stays connected");
    check(s_link_questions >= 25 && s_link_questions <= 30, "ARCI is asked about every 10 s");
    s_arci_answers = false;
    sim_run(12'000);
    check(model().link() == Link::Connected, "one lost answer is not a lost link");
    sim_run(25'000);
    check(model().link() == Link::Lost && take_notified(Part::Link) == 1, "the link is lost after 25 s");
    check(!s_asking, "the questions stop with the link");
    sim_run(200);
    check(model().meter_dots().signal_or_power == 0, "no old value stays on the meter");
    check(std::ranges::all_of(model().signal_history(), [](int8_t dots) { return dots == radio::SignalHistory::kEmpty; }),
          "no history stays without the link");
    take_sent();
    s_arci_answers = true;
    sim_run(12'000);
    check(model().link() == Link::Connected && take_notified(Part::Link) == 1, "the answer of ARCI connects again");
    check(take_sent().starts_with("PS;"), "the power is asked when the link is back");
    switch_on();
    s_link_questions = 0;
    run_with_messages(60);
    check(s_link_questions == 0, "the link is not asked while messages come");
    check(take_sent().empty(), "with the radio on nothing is asked");
}

void test_link_lost_while_transmitting() {
    s_arci_answers = false;
    event(Kind::Tx);
    for (int i = 0; i < 4; i++) {  // Only IF in the queue: no message for the link
        sim_run(9000);
        event(Kind::If, 1);
    }
    check(model().link() == Link::Lost, "the link is lost in a transmission");
    take_sent();
    sim_run(30'000);
    check(take_sent().empty(), "nothing else is asked without a link");
    s_arci_answers = true;
    stop_transmitting();
    check(model().link() == Link::Connected, "connected again");
    switch_on();
}

void test_radio_switched_off() {
    s_power = CatPowerReport::Off;
    run_with_messages(5);
    check(model().link() == Link::RadioOff, "PS0 shows the radio as off");
    check(!s_asking, "the questions stop with the radio");
    check(take_sent().empty(), "no question while the link stands");
    sim_run(195'000);
    check(model().link() == Link::RadioOff, "a radio that is off is not a lost link");
    s_arci_answers = false;
    sim_run(40'000);
    check(model().link() == Link::Lost, "the link is lost with the radio off");
    s_arci_answers = true;
    run_with_messages(2);
    check(model().link() == Link::RadioOff, "the radio is still off when ARCI is back");
    check(take_sent() == "PS;", "the power is asked when ARCI is back");
    switch_on();
    check(model().link() == Link::Connected, "PS1 shows the radio as on");
}

// ARCI answers only UIDE; then
void test_updates_off() {
    const auto updates = [](int on) { lv_subject_set_int(&radio_updates_from_arci_subject, on); };
    using Answers = RadioModel::Answers;
    s_asking = false;
    check(model().answers() == Answers::All, "a radio that is on answers");
    s_asking = true;
    check(model().answers() == Answers::None, "no question while everything is asked");
    updates(0);
    check(!s_asking && model().answers() == Answers::None, "the questions stop with the updates");
    sim_run(60'000);
    check(model().link() == Link::Connected && take_sent().empty(), "nothing but UIDE; is asked with the updates off");
    updates(1);
    run_with_messages(2);
    check(take_sent() == "PS;" && model().answers() == Answers::None, "the power is asked when the updates are on again");
    switch_on();
    // Off and on again between two looks at the link
    updates(0);
    updates(1);
    run_with_messages(1);
    check(take_sent() == "PS;", "what changed in a short time is asked too");
    switch_on();

    s_power = CatPowerReport::Off;
    run_with_messages(3);
    check(model().answers() == Answers::ArciOnly, "ARCI answers with the radio off");
    updates(0);
    run_with_messages(5);
    take_sent();
    updates(1);
    run_with_messages(5);
    check(take_sent() == "PS;", "the radio can have been switched on in the meantime");
    switch_on();
}

// Whether it transmits is not known: nothing may be switched
void test_transmit_not_known() {
    run_with_messages(2);
    check(model().transmit_known(), "the state is known");
    s_state_questions = 0;
    run_with_messages(60);
    check(s_state_questions == 0, "with automatic updates it is not asked again");

    lv_subject_set_int(&radio_updates_from_arci_subject, 0);
    check(!model().transmit_known(), "with the updates off a transmission is not told");
    take_notified(Part::Transmit);
    s_tells_state = false;
    lv_subject_set_int(&radio_updates_from_arci_subject, 1);
    run_with_messages(5);
    check(!model().transmit_known() && s_state_questions >= 4, "IF; is asked until it is answered");
    event(Kind::Tx);
    check(model().transmit_known() && model().transmit().transmitting(), "a start of a transmission is an answer");
    run_with_messages(40);
    check(!model().transmit().transmitting() && !model().transmit_known(), "after a lost end nothing is known");
    s_tells_state = true;
    run_with_messages(2);
    check(model().transmit_known(), "known again");

    s_ai_mode = AI_MODE_OFF;
    s_state_questions = 0;
    run_with_messages(10);
    check(model().transmit_known() && s_state_questions >= 9, "without automatic updates it is asked each second");
    s_tells_state = false;
    take_notified(Part::Transmit);
    run_with_messages(6);
    check(!model().transmit_known() && take_notified(Part::Transmit) == 1, "an old answer does not count");
    s_ai_mode = AI_MODE_ON;
    s_tells_state = true;
    run_with_messages(2);

    s_arci_answers = false;
    sim_run(40'000);
    check(!model().transmit_known(), "not known without a link");
    s_arci_answers = true;
    run_with_messages(3);
    check(model().transmit_known(), "and known when it is back");
    switch_on();
    take_sent();
}

radio::VfoState on_vfo() { return {.a_hz = 14'195'000, .b_hz = 14'210'000, .memory_hz = 0}; }

radio::VfoState on_channel(int channel) {
    radio::VfoState state = on_vfo();
    state.receive = state.transmit = radio::Vfo::Memory;
    state.memory_hz = 7'090'000;
    state.memory_channel = channel;
    return state;
}

void answer(int channel, const char *name) {
    memory_channel_data_t data = {};
    data.valid = true;
    data.channel = static_cast<uint16_t>(channel);
    std::snprintf(data.name, sizeof(data.name), "%s", name);
    post(radio_memory_channel_subject, data);
}

void test_memory_channel() {
    post(radio_vfo_consolidated_subject, on_vfo());
    check(model().vfo().main_hz == 14'195'000 && model().vfo().main_vfo == 'A', "VFO A is shown");
    take_notified(Part::Vfo);
    post(radio_vfo_consolidated_subject, on_vfo());
    check(take_notified(Part::Vfo) == 0, "an equal state tells nothing");

    for (int i = 0; i < 2; i++) {
        post(radio_vfo_consolidated_subject, on_channel(7));
        check(model().vfo().main_vfo == 'M' && model().vfo().memory_channel == 7, "the channel is shown");
        check(!model().vfo().memory_name_known, "at each entry the name waits for the answer");
        answer(8, "OTHER");
        check(!model().vfo().memory_name_known, "the name of another channel is not taken");
        answer(7, "NET 40");
        check(model().vfo().memory_name_known && std::string(model().vfo().memory_name.data()) == "NET 40",
              "the name is shown");
        post(radio_vfo_consolidated_subject, on_vfo());
        check(model().vfo().main_vfo == 'A' && model().vfo().memory_channel == -1, "back on the VFO");
    }
}

void test_split() {
    radio::VfoState split = on_vfo();
    split.transmit = radio::Vfo::B;
    split.split = true;
    post(radio_vfo_consolidated_subject, split);
    check(model().vfo().main_vfo == 'A' && model().vfo().second_hz == 14'210'000, "the receive VFO is the main one in split");
    event(Kind::Tx);
    check(model().vfo().main_vfo == 'B' && model().vfo().main_hz == 14'210'000, "the transmit VFO comes up");
    event(Kind::Rx);
    check(model().vfo().main_vfo == 'A', "the receive VFO comes back");
    post(radio_vfo_consolidated_subject, on_vfo());
    stop_transmitting();

    take_notified(Part::Vfo);
    radio::VfoState no_split = on_vfo();
    no_split.split_known = true;
    post(radio_vfo_consolidated_subject, no_split);
    check(take_notified(Part::Vfo) && model().vfo().split_known, "no split is news too, when it was not known");
}

void test_turned_value() {
    take_notified(Part::TurnedValue);
    console("UIPC050;");
    sim_run(50);
    check(model().turned_value() && model().turned_value()->control == radio::Control::Power &&
              model().turned_value()->value == 50,
          "the value is shown");
    console("UIPC055;");
    sim_run(500);
    check(model().turned_value() && model().turned_value()->value == 55, "the next step is shown");
    check(take_notified(Part::TurnedValue) == 2, "each step is told once");
    console("UIMN0;");
    sim_run(50);
    check(!model().turned_value() && take_notified(Part::TurnedValue) == 1, "ARCI closes it");
    check(!model().close_turned_value() && take_sent().empty(), "there is nothing to close");

    console("UIPC060;");
    sim_run(50);
    check(model().close_turned_value(), "the operator closes it");
    check(!model().turned_value() && take_sent() == "UIMN0;", "ARCI is told");
    console("UIMN0;");
    sim_run(5000);
    check(!model().turned_value() && take_sent().empty(), "it stays closed");
}

void test_gain() {
    take_notified(Part::TurnedValue);
    lv_subject_set_int(&radio_af_gain_subject, 100);
    lv_subject_set_int(&radio_rf_gain_subject, 255);
    check(!model().turned_value() && take_notified(Part::TurnedValue) == 0, "the first value is not a change");
    lv_subject_set_int(&radio_af_gain_subject, 101);
    check(model().turned_value() && model().turned_value()->control == radio::Control::AfGain &&
              model().turned_value()->value == 101,
          "a new AF gain is shown");
    sim_run(1900);
    check(model().turned_value().has_value(), "it stays for 2 s");
    sim_run(300);
    check(!model().turned_value() && take_notified(Part::TurnedValue) == 2, "it closes by itself");
    lv_subject_set_int(&radio_rf_gain_subject, 254);
    check(model().turned_value() && model().turned_value()->control == radio::Control::RfGain, "RF gain too");
    sim_run(3000);
}

void test_mode_questions() {
    take_sent();
    lv_subject_set_int(&radio_mode_subject, 3);
    const std::string cw = take_sent();
    check(count(cw, "FW;") == 1 && count(cw, "IS;") == 1 && count(cw, "SH;") == 0, "CW asks its filter");
    kenwood_if_data_t data = {};
    data.mode = 3;
    post(radio_if_data_subject, data);
    check(take_sent().empty(), "the same mode is not asked again");
    lv_subject_set_int(&radio_mode_subject, 2);
    check(count(take_sent(), "SH;") == 1, "SSB asks its filter");
    lv_subject_set_int(&radio_data_mode_subject, 1);
    check(count(take_sent(), "SH;") == 1, "DATA asks its filter");
}

void test_transverter_and_notch_questions() {
    lv_subject_notify(&radio_transverter_state_subject);
    check(take_sent() == "FA;FB;", "new transverter data asks for the frequencies");
    lv_subject_set_int(&radio_transverter_enabled_subject, 1);
    check(take_sent() == "FA;FB;", "the transverter switch asks for the frequencies");
    lv_subject_set_int(&radio_notch_subject, NOTCH_AUTO);
    check(take_sent().empty(), "the automatic notch has no position");
    lv_subject_set_int(&radio_notch_subject, NOTCH_MANUAL_NORMAL);
    lv_subject_set_int(&radio_notch_subject, NOTCH_MANUAL_WIDE);
    check(take_sent() == "BP;BP;", "a manual notch asks for its position");
}

void test_deleted_screen(lv_obj_t *screen) {
    lv_obj_delete(screen);
    for (int &notified : s_notified) notified = 0;
    event(Kind::Tx);
    sim_run(1000);
    event(Kind::Rx);
    sim_run(1000);
    for (const int notified : s_notified) check(notified == 0, "a deleted screen hears nothing");
}

template <Part part>
void observe(lv_obj_t *screen) {
    model().observe(part, [](lv_observer_t *, lv_subject_t *) { s_notified[static_cast<size_t>(part)]++; }, screen);
}
}  // namespace

esp_err_t uart_write_message(const char *message) {
    if (std::string_view(message) == "UIDE;") {
        s_link_questions++;
        s_message = s_message || s_arci_answers;
        return ESP_OK;
    }
    if (std::string_view(message) == "IF;" && !model().transmit().transmitting()) {
        s_state_questions++;
        if (s_tells_state) event(Kind::If, 0);
        return ESP_OK;
    }
    s_sent += message;
    return ESP_OK;
}
cat_ai_mode_t cat_polling_get_ai_mode(void) { return s_ai_mode; }
void cat_request_transverter_display_refresh(void) { s_sent += "FA;FB;"; }
void cat_polling_ask_everything(void) {
    s_asks++;
    s_asking = true;
}
void cat_polling_stop_asking(void) { s_asking = false; }
bool cat_polling_is_asking(void) { return s_asking; }
bool cat_check_and_reset_activity_flag(void) { return std::exchange(s_message, false); }
CatPowerReport cat_take_power_report() { return std::exchange(s_power, CatPowerReport::None); }
radio::ConsoleMessage cat_take_console_message() { return std::exchange(s_console, {}); }

int main() {
    sim_init(80, 48, 80 * 20, false);
    check(radio_subjects_init() == ESP_OK, "the subjects");
    check(model().start() == ESP_OK, "the start");
    take_sent();

    lv_obj_t *screen = lv_obj_create(nullptr);
    observe<Part::Meters>(screen);
    observe<Part::Transmit>(screen);
    observe<Part::Vfo>(screen);
    observe<Part::Link>(screen);
    observe<Part::TurnedValue>(screen);
    observe<Part::SignalHistory>(screen);

    test_first_state_reaches_a_screen();
    test_questions_at_the_start();
    test_meter_on_receive();
    test_equal_values_in_two_transmissions();
    test_history_and_last_transmission();
    test_late_samples_after_the_end();
    test_long_transmission();
    test_lost_end();
    test_short_transmission();
    test_tuner();
    test_link();
    test_link_lost_while_transmitting();
    test_radio_switched_off();
    test_updates_off();
    test_transmit_not_known();
    test_memory_channel();
    test_split();
    test_turned_value();
    test_gain();
    test_mode_questions();
    test_transverter_and_notch_questions();
    test_deleted_screen(screen);

    if (s_failures == 0) std::printf("ok\n");
    return s_failures == 0 ? 0 : 1;
}
