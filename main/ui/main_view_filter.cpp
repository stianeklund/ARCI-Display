#include "main_view_filter.h"

#include <string_view>

#include "large_filter_data.h"
#include "main_view_values.h"
#include "radio/bands.h"
#include "radio/radio_subjects.h"
#include "radio_model.h"
#include "uart.h"

using Form = ui::LargeFilterData::Form;
using radio::Control;
using radio::FilterControl;

namespace {
constexpr uint32_t kTickMs = 20;

bool connected() { return radio_model().link() == radio::LinkMonitor::State::Connected; }
bool locked() { return lv_subject_get_int(&radio_lock_subject) > 0; }

bool in_filter(const std::optional<radio::Adjustment> &turned) {
    return turned && (turned->control == Control::Notch || turned->control == Control::IfShift);
}

radio::TurnedFilter::Place place_in_use() {
    const auto &vfo = *static_cast<const radio::VfoState *>(lv_subject_get_pointer(&radio_vfo_consolidated_subject));
    return {.band = radio::radio_band_index(vfo.hz_in_use()), .vfo = static_cast<int>(vfo.in_use()), .memory_channel = vfo.memory_channel};
}

// While ARCI has the notch open MULTI goes on from the place it had then, not from the one of a finger. So after a finger
// ARCI opens it again
bool send(const char *message) {
    const bool notch = std::string_view(message) == "BP;" && radio_model().open_in_arci() == Control::Notch;
    return uart_write_message(notch ? "BP;UIMN0;UINF;" : message) == ESP_OK;
}
}  // namespace

void MainViewFilter::create(ui::Action changed) {
    changed_ = changed;
    timer_ = lv_timer_create([](lv_timer_t *timer) { static_cast<MainViewFilter *>(lv_timer_get_user_data(timer))->tick(); },
                             kTickMs, this);
    lv_timer_pause(timer_);
}

void MainViewFilter::update(std::optional<radio::Touch> strip) {
    read_radio();
    form_ = Form::Closed;
    form_ = form_for(strip);
    if (connected() && changing()) lv_timer_resume(timer_);
}

void MainViewFilter::read_radio() {
    if (!connected()) recent_ = {};
    if (!connected() || locked()) {
        editor_.cancel();
        held_.reset();
    }
    // The answers to the questions of a finger, or of a start, are no knob
    const bool by_knob = editor_.idle() && radio_model().answers() == RadioModel::Answers::All;
    const radio::FilterReadings readings = filter_readings();
    editor_.set_radio(readings);
    if (connected()) recent_.set_radio(readings, place_in_use(), by_knob, lv_tick_get());
}

void MainViewFilter::tick() {
    read_radio();
    const uint32_t now = lv_tick_get();
    if (connected()) editor_.tick(now, send);
    if (held_) recent_.touched(*held_, now);
    recent_.tick(now);
    changed_();
    if (!connected() || !changing()) lv_timer_pause(timer_);
}

Form MainViewFilter::form_for(std::optional<radio::Touch> strip) const {
    const ui::LargeFilterOpens opens = large_filter_opens();
    if (strip == radio::Touch::Filter) return opens == ui::LargeFilterOpens::Never ? Form::Closed : Form::Filter;
    if (strip == radio::Touch::Notch) return Form::Notch;  // Always: a touch has no other way to move the notch
    const bool shown = opens == ui::LargeFilterOpens::ByKnobOrTap && !strip && connected() && active() && filter_view(readings()).known();
    return shown ? Form::Knob : Form::Closed;
}

// ---- What is being changed

void MainViewFilter::on_turned_value() {
    const std::optional<radio::Adjustment> &turned = radio_model().turned_value();
    if (!in_filter(turned)) {
        if ((turned || console_) && !held_) recent_.forget();
        if (!turned) console_.reset();
        return;
    }
    if (turned == console_) return;
    console_ = turned;
    // ARCI sends only this message then, not the one of the radio
    lv_subject_t &subject = turned->control == Control::Notch ? radio_notch_freq_subject : radio_cw_shift_hz_subject;
    lv_subject_set_int(&subject, turned->value);
}

void MainViewFilter::forget() { recent_.forget(); }

std::optional<FilterControl> MainViewFilter::active() const {
    std::optional<FilterControl> control = recent_.control();
    const std::optional<radio::Adjustment> &turned = radio_model().turned_value();
    if (!control && in_filter(turned)) control = turned->control == Control::Notch ? FilterControl::Notch : FilterControl::Shift;
    if (!control && form_ == Form::Notch) control = FilterControl::Notch;
    if (!control) return {};
    const bool there = control == FilterControl::Notch ? manual_notch_hz(readings()) > 0
                                                       : has_control(filter_kind(readings()), *control);
    return there ? control : std::nullopt;
}

ui::LargeFilterData MainViewFilter::large_filter() const {
    return large_filter_data(editor_, form_, active(), lv_subject_get_int(&radio_solid_filter_graph_subject) > 0);
}

// ---- Fingers

void MainViewFilter::hold(ui::FilterHandle handle) {
    held_ = control_of(handle);
    editor_.hold(*held_);
    touched(*held_);
}

void MainViewFilter::pull(float distance, float per_hz) {
    if (!held_) return;
    editor_.pull(distance, per_hz);
    touched(*held_);
}

void MainViewFilter::step_notch(int steps) {
    editor_.step_notch(steps);
    touched(FilterControl::Notch);
}

void MainViewFilter::release() {
    if (!held_) return;
    held_.reset();
    editor_.release();
    changed_();
}

void MainViewFilter::touched(FilterControl control) {
    recent_.touched(control, lv_tick_get());
    lv_timer_resume(timer_);
    changed_();
}
