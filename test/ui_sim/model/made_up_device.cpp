#include "made_up_device.h"

#include <cstdio>
#include <cstring>
#include <utility>

#include "antenna_link.h"
#include "arci_macros.h"
#include "cat_parser.h"
#include "cat_state.hpp"
#include "esp_system.h"
#include "gfx/lcd_init.h"
#include "macro_library.h"
#include "memory_monitor.h"
#include "radio/all_questions.h"
#include "radio/antenna_choice.h"
#include "radio/cat_replies.h"
#include "radio/radio_subject_updater.h"
#include "radio/radio_subjects.h"
#include "radio_model.h"
#include "uart.h"
#include "websocket_client.h"

MadeUpDevice device;

namespace {
bool s_message = false;

struct MenuSubject {
    int number;
    lv_subject_t *subject;
};
constexpr MenuSubject kMenuSubjects[] = {
    {6, &radio_cw_sidetone_volume_subject}, {40, &radio_cw_pitch_hz_subject},
    {53, &radio_fm_mic_gain_subject},       {71, &radio_usb_input_level_subject},
    {72, &radio_usb_output_level_subject},  {73, &radio_acc2_input_level_subject},
    {74, &radio_acc2_output_level_subject},
};

std::string text_of(const char *format, auto... values) {
    char text[128];
    std::snprintf(text, sizeof text, format, values...);
    return text;
}

void send(const char *message) {
    device.sent += message;
    std::string one;
    for (const char c : std::string(message)) {
        one += c;
        if (c == ';') device.waiting.push_back(std::exchange(one, {}));
    }
}

// "UIFF1;" sets, "UIFF;" asks, and both are answered with the value in use
void answer_switch(const std::string &frame, int &value, lv_subject_t &subject) {
    if (frame.size() == 6) value = frame[4] - '0';
    lv_subject_set_int(&subject, value);
}

void answer_menu(const std::string &frame) {
    const int number = std::stoi(frame.substr(2, 3));
    if (!device.menus.contains(number)) return;
    int &position = device.menus[number];
    if (frame.size() > 10) position = std::stoi(frame.substr(9));
    const auto answer = radio::parse_radio_menu(text_of("EX%03d0000%d;", number, position));
    for (const MenuSubject &menu : kMenuSubjects) {
        if (answer && menu.number == number) lv_subject_set_int(menu.subject, answer->value);
    }
}

struct MacroAnswer {
    std::string text;
    uint32_t due;
};
std::vector<MacroAnswer> s_macro_answers;  // On their way

void post_macro(const std::string &text) {
    if (!device.macro_answers_lost.empty() && text.starts_with(device.macro_answers_lost)) return;
    s_macro_answers.push_back({text, lv_tick_get() + device.macro_answer_ms});
}

void deliver_macros() {
    while (!s_macro_answers.empty() && static_cast<int32_t>(lv_tick_get() - s_macro_answers.front().due) >= 0) {
        macro_library_post_reply(radio::parse_macro_reply(s_macro_answers.front().text, COMMAND_BUFFER_SIZE - 1));
        s_macro_answers.erase(s_macro_answers.begin());
    }
}

void answer_macros(const std::string &frame) {
    radio::MacroStore &macros = device.macros;
    const radio::MacroReply change = radio::parse_macro_reply(frame, COMMAND_BUFFER_SIZE - 1);
    if (frame == "MXA;" || frame.starts_with("MXR")) {
        post_macro(arci_macro_answer(macros, frame));
    } else if (change.kind == radio::MacroReplyKind::Macro) {
        macros.set(change.macro);
    } else if (change.kind == radio::MacroReplyKind::OnePlace) {
        macros.set_place(change.place, change.macro.id);
        post_macro(frame);
    } else if (change.kind == radio::MacroReplyKind::Deleted) {
        macros.erase(change.macro.id);
        post_macro(frame);
    }
}

template <typename T>
void post(lv_subject_t &subject, const T &value) {
    *static_cast<T *>(const_cast<void *>(lv_subject_get_pointer(&subject))) = value;
    lv_subject_notify(&subject);
}
}  // namespace

void MadeUpDevice::answer() {
    for (const std::string &frame : std::exchange(waiting, {})) {
        if (!link) continue;
        if (frame.starts_with("UIDE")) {
            if (frame.size() == 6) updates = frame[4] == '1';
            lv_subject_set_int(&radio_updates_from_arci_subject, updates);
        }
        if (!updates) continue;
        if (frame.starts_with("UIFF")) answer_switch(frame, filter_follows, radio_auto_filter_b_split_cw_subject);
        if (frame.starts_with("UIXD")) answer_switch(frame, offset_by_arci, radio_transverter_enabled_subject);
        if (frame.starts_with("MX")) answer_macros(frame);
        if (!power) continue;
        if (frame.starts_with("EX")) answer_menu(frame);
        if (frame.starts_with("KS")) {
            if (frame.size() > 3) keyer_wpm = std::stoi(frame.substr(2, 3));
            lv_subject_set_int(&radio_cw_speed_subject, keyer_wpm);
        }
        if (frame.starts_with("AN")) {
            if (frame.size() > 3) connector = radio::connector_of(frame[2]).value_or(connector);
            lv_subject_set_int(&radio_antenna_select_subject, connector);
        }
    }
    deliver_macros();
    s_message = s_message || (link && power && updates);
}

void MadeUpDevice::set_macro(int id, int place, const char *name, const char *command) {
    radio::Macro macro = {.id = static_cast<uint8_t>(id)};
    std::snprintf(macro.name, sizeof macro.name, "%s", name);
    std::snprintf(macro.command, sizeof macro.command, "%s", command);
    macros.set(macro);
    if (place > 0) macros.set_place(place, macro.id);
}

void MadeUpDevice::event(radio::RadioEvent::Kind kind, int value) {
    post(radio_event_subject, radio::RadioEvent{kind, static_cast<uint8_t>(value)});
}

void MadeUpDevice::switch_state(int active) {
    antenna_system_state_t state = {};
    state.active_antenna = static_cast<uint8_t>(active);
    state.reported = true;
    constexpr const char *kNames[] = {"Triband", "Inverted V", "Fan Dipole", "Vertical", "DXC", "Relay 6", "Relay 7", "Relay 8"};
    for (int i = 0; i < MAX_ANTENNA_RELAYS; i++) {
        state.antennas[i].available = i < 4 && i != 1;
        std::snprintf(state.antennas[i].name, ANTENNA_NAME_MAX_LENGTH, "%s", kNames[i]);
    }
    post(radio_antenna_state_subject, state);
}

// ---- What the firmware has in place of these

esp_err_t uart_write_message(const char *message) {
    if (device.queue_full) return ESP_FAIL;
    if (std::strcmp(message, radio::kStripOpen) == 0) return ESP_OK;
    if (std::strncmp(message, "UISN", 4) == 0) {  // ARCI does not answer it
        device.settings_told_open = std::strcmp(message, radio::kSettingsOpen) == 0;
        device.settings_told++;
        return ESP_OK;
    }
    if (std::strcmp(message, "IF;") == 0 && !radio_model().transmit().transmitting()) {
        if (device.link && device.updates) device.event(radio::RadioEvent::Kind::If);
    } else if (std::strcmp(message, "UIDE;") != 0) {
        send(message);
    } else if (device.link) {  // The link check
        s_message = true;
        device.waiting.push_back(message);
    }
    return ESP_OK;
}
void cat_request_transverter_display_refresh(void) { device.frequency_questions++; }
bool cat_check_and_reset_activity_flag(void) { return std::exchange(s_message, false); }
CatPowerReport cat_take_power_report(void) {
    if (!device.link || !device.updates) return CatPowerReport::None;
    return device.power ? CatPowerReport::On : CatPowerReport::Off;
}
bool cat_take_arci_started(void) { return std::exchange(device.arci_started, false); }
radio::ConsoleMessage cat_take_console_message(void) { return std::exchange(device.console, {}); }
radio::KnobEvent cat_take_knob_event(void) {
    if (device.knob.empty()) return {};
    const radio::KnobEvent event = device.knob.front();
    device.knob.erase(device.knob.begin());
    return event;
}
void radio_set_xvtr_offset_mix_enabled(bool enabled) { device.offset_by_display = enabled; }

esp_err_t cat_polling_set_ai_mode(cat_ai_mode_t mode) {
    if (!device.ai_can_be_sent) return ESP_FAIL;
    device.ai_mode = mode;
    return ESP_OK;
}
void cat_polling_ask_everything(void) {
    for (const char *question : radio::kAllQuestions) uart_write_message(question);
}
void cat_polling_stop_asking(void) {}
bool cat_polling_is_asking(void) { return !device.waiting.empty(); }
void cat_polling_set_expected_ai_mode(cat_ai_mode_t) {}
cat_ai_mode_t cat_polling_get_ai_mode(void) { return device.ai_mode; }
void cat_polling_set_user_override(bool enabled) { device.polling = enabled; }

bool radio_subject_set_pointer_async(lv_subject_t *subject, const void *data, size_t size) {
    std::memcpy(const_cast<void *>(lv_subject_get_pointer(subject)), data, size);
    lv_subject_notify(subject);
    return true;
}

void lcd_set_backlight_level(uint8_t level) {
    device.backlight = level;
    if (level > 0) device.last_backlight = level;
}
uint8_t lcd_get_backlight_level(void) { return device.backlight; }
void lcd_set_backlight_enabled(bool enabled) { device.backlight = enabled ? device.last_backlight : 0; }
esp_err_t uart_write_raw(const char *, size_t) { return ESP_OK; }
void esp_restart(void) { device.restarts++; }
void log_heap_status(const char *) {}

esp_err_t settings_load(user_settings_t *settings) {
    *settings = device.saved;
    return ESP_OK;
}
esp_err_t settings_request_save(const user_settings_t *settings) {
    device.saved = *settings;
    device.saves++;
    return ESP_OK;
}
bool settings_save_pending(void) { return device.save_pending; }

void antenna_link_set_enabled(bool enabled) { device.switch_used = enabled; }
void antenna_link_select(uint8_t antenna) { device.switch_wanted = antenna; }
void antenna_link_allow_switching(bool allowed) { device.switching_allowed = allowed; }
bool websocket_client_is_connected(void) { return device.switch_used && device.switch_answers; }
