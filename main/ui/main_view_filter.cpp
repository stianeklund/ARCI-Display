#include "main_view_filter.h"

#include <string_view>

#include "large_filter_data.h"
#include "link_fault.h"
#include "main_view_parts.h"
#include "main_view_values.h"
#include "radio/bands.h"
#include "radio/radio_subjects.h"
#include "radio_model.h"
#include "remote/remote_client.h"
#include "remote_built.h"
#include "settings_boot.h"
#include "uart.h"

using Form = ui::LargeFilterData::Form;
using radio::Control;
using radio::FilterControl;

namespace {
constexpr uint32_t kTickMs = 20;

// Whether a change of the filter can reach the radio, and what it says of it arrives
bool connected() {
    return radio_model().link() == radio::LinkMonitor::State::Connected && link_fault() != LinkFault::RemoteLost;
}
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

// Only a build with the client of a radio unit has the sound of the radio, and so a filter in it
radio::ListeningFilter &listening_filter() {
    static radio::ListeningFilter filter(
        [](const char *message) { return uart_write_message(message) == ESP_OK; },
        [](std::optional<radio::ListeningEdges> edges) {
            if constexpr (kRemoteBuilt) edges ? remote_listen(edges->low_hz, edges->high_hz) : remote_listen_off();
        });
    return filter;
}

bool call_up() {
    if constexpr (kRemoteBuilt) return remote_status().state == ui::RemoteState::Connected;
    return false;
}

bool has_cuts() { return has_control(filter_kind(filter_readings()), FilterControl::LowCut); }
}  // namespace

std::optional<radio::ListeningEdges> listening_edges() { return listening_filter().heard(); }

void MainViewFilter::create(ui::Action changed) {
    changed_ = changed;
    if constexpr (kRemoteBuilt) listening_filter().restore(settings_in_use().listening);
    timer_ = lv_timer_create([](lv_timer_t *timer) { static_cast<MainViewFilter *>(lv_timer_get_user_data(timer))->tick(); },
                             kTickMs, this);
    lv_timer_pause(timer_);
}

void MainViewFilter::update(std::optional<radio::Touch> strip) {
    read_radio();
    form_ = Form::Closed;
    form_ = form_for(strip);
    if (waits()) lv_timer_resume(timer_);
}

void MainViewFilter::read_radio() {
    if (!connected()) recent_ = {};
    if (!connected() || locked()) {
        editor_.cancel();
        held_.reset();
        listening_filter().release();
    }
    // The answers to the questions of a finger, or of a start, are no knob
    bool by_knob = editor_.idle() && radio_model().answers() == RadioModel::Answers::All;
    const radio::FilterReadings readings = filter_readings();
    editor_.set_radio(readings);
    if constexpr (kRemoteBuilt) {
        // Nor are the values that the listening filter sets, and behind it those of the radio are not the picture
        const bool before = listening_filter().working();
        tick_listening(readings);
        by_knob = by_knob && !before && !listening_filter().working() && !listening();
    }
    if (connected()) recent_.set_radio(readings, place_in_use(), by_knob, lv_tick_get());
}

void MainViewFilter::tick_listening(const radio::FilterReadings &readings) {
    const RadioModel &model = radio_model();
    const radio::TxTracker &transmit = model.transmit();
    listening_filter().tick(
        lv_tick_get(),
        {.readings = readings,
         .heard = connected(),
         .call = call_up(),
         .may_change = !locked() && model.transmit_known() && !transmit.transmitting() && !transmit.tuner_active(),
         .answered = editor_.idle() && model.answers() == RadioModel::Answers::All,
         .wide_view = settings_in_use().listen_view == ui::ListenView::Wide});
    // Kept over a restart. The flash is written when nothing has changed for a while
    if (settings_in_use().listening != listening_filter().state()) {
        settings_in_use().listening = listening_filter().state();
        settings_in_use_save();
    }
}

bool MainViewFilter::waits() const { return (connected() && changing()) || listening_filter().working(); }

void MainViewFilter::tick() {
    const auto &lf = listening_filter();
    const bool before_idle = editor_.idle();
    const auto before_shown = editor_.shown();
    const auto before_control = recent_.control();
    const bool before_on = lf.on();
    const bool before_working = lf.working();
    const auto before_heard = lf.heard();
    const auto before_view = lf.view();
    const bool before_waits = waits();

    read_radio();
    const uint32_t now = lv_tick_get();
    if (connected()) editor_.tick(now, send);
    if (held_) recent_.touched(*held_, now);
    recent_.tick(now);

    const bool after_waits = waits();
    const bool changed = held_.has_value() || after_waits != before_waits || editor_.idle() != before_idle ||
                         editor_.shown() != before_shown || recent_.control() != before_control ||
                         lf.on() != before_on || lf.working() != before_working || lf.heard() != before_heard ||
                         lf.view() != before_view;
    if (changed) changed_();
    if (!after_waits) lv_timer_pause(timer_);
}

Form MainViewFilter::form_for(std::optional<radio::Touch> strip) const {
    if (strip == radio::Touch::Filter) return Form::Filter;
    if (strip == radio::Touch::Notch) return Form::Notch;
    const bool shown = !strip && connected() && active() && filter_view(readings()).known();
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
    // A shift of the radio that the console turns is not in the picture of the listening filter
    if (!control && in_filter(turned) && !(listening() && turned->control == Control::IfShift)) {
        control = turned->control == Control::Notch ? FilterControl::Notch : FilterControl::Shift;
    }
    if (!control && form_ == Form::Notch) control = FilterControl::Notch;
    if (!control) return {};
    const bool there = control == FilterControl::Notch ? manual_notch_hz(readings()) > 0
                                                       : listening() || has_control(filter_kind(readings()), *control);
    return there ? control : std::nullopt;
}

ui::LargeFilterData MainViewFilter::large_filter() const {
    std::optional<HeardFilter> heard;
    if (listening()) heard = HeardFilter{view(), listening_filter().ruler()};
    ui::LargeFilterData data =
        large_filter_data(editor_, form_, active(), lv_subject_get_int(&radio_solid_filter_graph_subject) > 0, heard);
    if (form_ == Form::Filter && listening_filter().offered()) data.listen = listening_filter().on();
    // It lies in the place of the waterfall, so it runs the same way
    data.mirrored = waterfall_shown() != ui::Waterfall::Off && radio::lower_sideband(readings().cat_mode);
    return data;
}

// ---- The listening filter

radio::FilterView MainViewFilter::view() const { return listening() ? *listening_filter().view() : filter_view(readings()); }

bool MainViewFilter::listening() const { return listening_filter().on() && listening_filter().view().has_value(); }

bool MainViewFilter::knob_listens() const { return listening() && listening_filter().offered(); }

bool MainViewFilter::toggle_listening() {
    if (!listening_filter().toggle()) return false;
    held_.reset();
    recent_.forget();  // What was changed before was a value of the other filter
    lv_timer_resume(timer_);
    changed_();
    return true;
}

void MainViewFilter::turn_width(int clicks) {
    listening_filter().turn_width(clicks);
    turned(has_cuts() ? FilterControl::LowCut : FilterControl::Width);
}

void MainViewFilter::turn_shift(int clicks, int speed) {
    listening_filter().turn_shift(clicks, speed);
    turned(has_cuts() ? FilterControl::HighCut : FilterControl::Shift);
}

// With cuts both lines are amber then, as for a width
void MainViewFilter::reset_listening() {
    listening_filter().reset();
    turned(FilterControl::Width);
}

// As what a knob of ARCI turns at the radio. Not while the filter may not be changed
void MainViewFilter::turned(FilterControl control) {
    if (locked() || radio_model().transmit().transmitting()) return;
    recent_.turned(control, lv_tick_get());
    lv_timer_resume(timer_);
    changed_();
}

// ---- Fingers

void MainViewFilter::hold(ui::FilterHandle handle) {
    held_ = control_of(handle);
    held_listening_ = listening() && *held_ != FilterControl::Notch;  // The notch is the radio's
    held_listening_ ? listening_filter().hold(*held_) : editor_.hold(*held_);
    touched(*held_);
}

void MainViewFilter::pull(float distance, float per_hz) {
    if (!held_) return;
    held_listening_ ? listening_filter().pull(distance, per_hz) : editor_.pull(distance, per_hz);
    touched(*held_);
}

void MainViewFilter::step_notch(int steps) {
    editor_.step_notch(steps);
    touched(FilterControl::Notch);
}

void MainViewFilter::release() {
    if (!held_) return;
    held_.reset();
    held_listening_ ? listening_filter().release() : editor_.release();
    changed_();
}

void MainViewFilter::touched(FilterControl control) {
    recent_.touched(control, lv_tick_get());
    lv_timer_resume(timer_);
    changed_();
}
