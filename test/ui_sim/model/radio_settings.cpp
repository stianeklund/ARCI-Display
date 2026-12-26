// RadioSettings with the real subjects, model and LVGL timers. The other side is played by the test.
#include "radio_settings.h"

#include <cstdio>
#include <string>
#include <string_view>
#include <utility>

#include "cat_parser.h"
#include "cat_polling.h"
#include "radio/radio_subjects.h"
#include "radio/section_questions.h"
#include "radio_model.h"
#include "sim.h"
#include "uart.h"

namespace {
using radio::Refusal;
using Setting = radio::RadioSetting;

std::string s_sent;
bool s_queue_full = false;
bool s_message = false;
CatPowerReport s_power = CatPowerReport::None;
int s_notified = 0;
int s_asks = 0;  // For everything
bool s_asking = false;
int s_failures = 0;

void check(bool good, const char *what) {
    if (good) return;
    std::printf("FAILED: %s\n", what);
    s_failures++;
}

void expect_sent(const char *expected, const char *what) {
    const std::string sent = std::exchange(s_sent, {});
    if (sent != expected) std::printf("sent %s\n", sent.c_str());
    check(sent == expected, what);
}

void run_with_messages(uint32_t seconds) {
    for (uint32_t i = 0; i < seconds; i++) {
        s_message = true;
        sim_run(1000);
    }
}

void tell(radio::RadioEvent::Kind kind) {
    *static_cast<radio::RadioEvent *>(const_cast<void *>(lv_subject_get_pointer(&radio_event_subject))) = {kind, 0};
    lv_subject_notify(&radio_event_subject);
}

RadioSettings &settings() { return radio_settings(); }

void test_not_known_before_the_answer() {
    for (size_t i = 0; i < radio::kRadioSettingCount; i++) {
        const Setting setting = static_cast<Setting>(i);
        if (setting != Setting::FilterFollowsVfo) check(settings().value(setting) == -1, "not known at the start");
    }
    check(settings().change(Setting::UsbInput, 3) == Refusal::LinkLost, "nothing can be set before the first message");
    settings().open_section(radio::kAudioQuestions);
    sim_run(500);
    expect_sent("", "no questions without a link");
    run_with_messages(2);
    expect_sent("", "nor before the radio says that it is on");
    s_power = CatPowerReport::On;
    run_with_messages(2);
    expect_sent("", "nor when everything is asked");
    check(s_asks == 1, "everything is asked");
    s_asking = true;
    settings().open_section(radio::kCwQuestions);
    run_with_messages(1);
    expect_sent("", "nor while that goes on");
    s_asking = false;
    run_with_messages(1);
    expect_sent("", "nor after it");
    settings().open_section(radio::kAudioQuestions);
    run_with_messages(2);
    expect_sent(radio::kAudioQuestions, "a section is asked when it opens, once");
    lv_subject_set_int(&radio_usb_input_level_subject, 5);
    check(settings().value(Setting::UsbInput) == 5, "the answer is shown");
}

void test_change_with_answer() {
    s_notified = 0;
    check(settings().change(Setting::UsbInput, 6) == Refusal::None, "a change");
    check(settings().value(Setting::UsbInput) == 6 && s_notified == 1, "it is shown at once");
    check(lv_subject_get_int(&radio_usb_input_level_subject) == 5, "but the rest of the program waits for the answer");
    sim_run(500);
    expect_sent("EX07100006;EX0710000;", "command and question");
    lv_subject_set_int(&radio_usb_input_level_subject, 6);
    run_with_messages(2);
    check(settings().value(Setting::UsbInput) == 6, "it stays");
    settings().change(Setting::UsbInput, 6);
    sim_run(500);
    expect_sent("", "an equal value is not sent");
}

void test_change_that_arci_refuses() {
    settings().change(Setting::UsbInput, 7);
    run_with_messages(1);
    lv_subject_set_int(&radio_usb_input_level_subject, 6);
    s_notified = 0;
    run_with_messages(2);
    check(settings().value(Setting::UsbInput) == 6 && s_notified == 1, "the old value comes back");
    s_sent.clear();
}

void test_full_queue_and_closed_screen() {
    s_queue_full = true;
    settings().change(Setting::CwPitch, 650);
    settings().change(Setting::CwPitch, 700);
    settings().open_section(nullptr);
    sim_run(500);
    s_queue_full = false;
    run_with_messages(2);
    expect_sent("EX040000008;EX0400000;", "the last change is sent after the screen was closed");
}

void test_refusals() {
    lv_subject_set_int(&radio_lock_subject, 1);
    check(settings().change(Setting::Sidetone, 4) == Refusal::Locked, "locked");
    lv_subject_set_int(&radio_lock_subject, 0);
    lv_subject_set_int(&radio_transverter_enabled_subject, 0);
    s_sent.clear();
    tell(radio::RadioEvent::Kind::Tx);
    check(settings().change(Setting::TransverterByArci, 1) == Refusal::OnAir, "on air");
    check(settings().change(Setting::Sidetone, 4) == Refusal::None, "a level of the menu also works on air");
    sim_run(100);
    expect_sent("EX006000004;", "and is sent");
    tell(radio::RadioEvent::Kind::Rx);
    s_power = CatPowerReport::Off;
    run_with_messages(2);
    check(settings().change(Setting::Sidetone, 5) == Refusal::RadioOff, "radio off");
    check(settings().change(Setting::FilterFollowsVfo, 1) == Refusal::None, "ARCI still works");
    s_power = CatPowerReport::On;
    run_with_messages(3);
    s_sent.clear();
}

void test_questions_again_with_the_updates() {
    settings().open_section(radio::kCwQuestions);
    run_with_messages(1);
    expect_sent(radio::kCwQuestions, "asked at opening");
    lv_subject_set_int(&radio_updates_from_arci_subject, 0);
    run_with_messages(2);
    expect_sent("", "ARCI would not answer");
    check(settings().change(Setting::AntennaConnector, 1) == Refusal::TransmitUnknown, "it could be transmitting");
    s_asks = 0;
    lv_subject_set_int(&radio_updates_from_arci_subject, 1);
    s_power = CatPowerReport::On;
    run_with_messages(2);
    expect_sent("", "the section does not ask what is asked with everything");
    check(s_asks == 1, "everything is asked again");

    s_power = CatPowerReport::Off;
    run_with_messages(2);
    expect_sent("", "nothing is asked because the radio went off");
    lv_subject_set_int(&radio_updates_from_arci_subject, 0);
    run_with_messages(2);
    lv_subject_set_int(&radio_updates_from_arci_subject, 1);
    run_with_messages(2);
    expect_sent(radio::kCwQuestions, "with the radio off nobody else asks ARCI");
    s_power = CatPowerReport::On;
    run_with_messages(3);
    expect_sent("", "and with the radio on again everything is asked");
    settings().open_section(nullptr);
    run_with_messages(2);
    expect_sent("", "nothing after closing");
}
}  // namespace

esp_err_t uart_write_message(const char *message) {
    if (std::string_view(message) == "PS;" || std::string_view(message) == "UIDE;") return ESP_OK;  // Of RadioModel
    if (std::string_view(message) == "IF;") {
        tell(radio::RadioEvent::Kind::If);
        return ESP_OK;
    }
    if (s_queue_full) return ESP_FAIL;
    s_sent += message;
    return ESP_OK;
}
cat_ai_mode_t cat_polling_get_ai_mode(void) { return AI_MODE_ON; }
void cat_polling_ask_everything(void) { s_asks++; }
void cat_polling_stop_asking(void) {}
bool cat_polling_is_asking(void) { return s_asking; }
void cat_request_transverter_display_refresh(void) {}
bool cat_check_and_reset_activity_flag(void) { return std::exchange(s_message, false); }
CatPowerReport cat_take_power_report() { return std::exchange(s_power, CatPowerReport::None); }
radio::ConsoleMessage cat_take_console_message() { return {}; }

int main() {
    sim_init(80, 48, 80 * 20, false);
    check(radio_subjects_init() == ESP_OK, "the subjects");
    check(radio_model().start() == ESP_OK, "the start");
    lv_obj_t *screen = lv_obj_create(nullptr);
    settings().observe([](lv_observer_t *, lv_subject_t *) { s_notified++; }, screen);

    test_not_known_before_the_answer();
    test_change_with_answer();
    test_change_that_arci_refuses();
    test_full_queue_and_closed_screen();
    test_refusals();
    test_questions_again_with_the_updates();
    lv_obj_delete(screen);
    if (s_failures == 0) std::printf("radio settings: good\n");
    return s_failures != 0;
}
