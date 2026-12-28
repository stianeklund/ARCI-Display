#include "radio_settings.h"

#include <array>
#include <utility>

#include "link_fault.h"
#include "radio/radio_subjects.h"
#include "uart.h"

namespace {
constexpr uint32_t kTickMs = 20;

// In the order of radio::RadioSetting
constexpr std::array<lv_subject_t *, radio::kRadioSettingCount> kSubjects = {
    &radio_cw_sidetone_volume_subject,
    &radio_cw_pitch_hz_subject,
    &radio_fm_mic_gain_subject,
    &radio_usb_input_level_subject,
    &radio_usb_output_level_subject,
    &radio_acc2_input_level_subject,
    &radio_acc2_output_level_subject,
    &radio_auto_filter_b_split_cw_subject,
    &radio_transverter_enabled_subject,
    &radio_updates_from_arci_subject,
    &radio_antenna_select_subject,
    &radio_cw_speed_subject,
};
bool send(const char *message) { return uart_write_message(message) == ESP_OK; }
}  // namespace

RadioSettings &radio_settings() {
    static RadioSettings settings;
    return settings;
}

radio::RadioAvailability RadioSettings::availability() {
    using Link = radio::LinkMonitor::State;
    const Link link = radio_model().link();
    const radio::TxTracker &transmit = radio_model().transmit();
    return {.link = link == Link::Connected || link == Link::RadioOff,
            .power = link == Link::Connected,
            .transmitting = transmit.transmitting() || transmit.tuner_active(),
            .transmit_known = radio_model().transmit_known(),
            .locked = lv_subject_get_int(&radio_lock_subject) > 0,
            .updates = lv_subject_get_int(&radio_updates_from_arci_subject) != 0,
            .remote_lost = link_fault() == LinkFault::RemoteLost};
}

int RadioSettings::value(radio::RadioSetting setting) const {
    return sender_.wanted(setting).value_or(lv_subject_get_int(kSubjects[static_cast<size_t>(setting)]));
}

radio::Refusal RadioSettings::change(radio::RadioSetting setting, int value) {
    if (value == this->value(setting)) return radio::Refusal::None;
    const radio::Refusal refused = sender_.change(setting, value, availability());
    if (refused != radio::Refusal::None) return refused;
    start();
    lv_timer_resume(timer_);
    lv_subject_notify(&changed_);
    return refused;
}

void RadioSettings::open_section(const char *questions) {
    start();
    questions_ = questions;
    answers_ = radio_model().answers();
    ask_ = questions != nullptr;
    lv_timer_resume(timer_);
}

void RadioSettings::observe(lv_observer_cb_t callback, lv_obj_t *owner) {
    start();
    lv_subject_add_observer_obj(&changed_, callback, owner, nullptr);
    for (lv_subject_t *subject : kSubjects) lv_subject_add_observer_obj(subject, callback, owner, nullptr);
}

void RadioSettings::start() {
    if (timer_) return;
    lv_subject_init_pointer(&changed_, this);
    timer_ = lv_timer_create([](lv_timer_t *timer) { static_cast<RadioSettings *>(lv_timer_get_user_data(timer))->tick(); },
                             kTickMs, this);
}

void RadioSettings::tick() {
    const radio::RadioAvailability now = availability();
    using Answers = RadioModel::Answers;
    const Answers before = std::exchange(answers_, radio_model().answers());
    if (answers_ == Answers::None) ask_ = false;
    if (answers_ == Answers::ArciOnly && before == Answers::None) ask_ = questions_ != nullptr;
    // Some of the questions are for the radio. They wait for the call to the radio unit, and go out again after it
    if (std::exchange(remote_lost_, now.remote_lost) && !now.remote_lost) ask_ = questions_ != nullptr;
    if (ask_ && !now.remote_lost) ask_ = !send(questions_);
    if (sender_.tick(lv_tick_get(), now, send)) lv_subject_notify(&changed_);
    if (!questions_ && sender_.idle()) lv_timer_pause(timer_);
}
