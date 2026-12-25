#include "main_view_values.h"

#include "lvgl.h"
#include "radio/radio_subjects.h"
#include "radio_model.h"

namespace {
struct Place {
    int radio::RadioValues::*value;
    lv_subject_t *subject;
};
constexpr Place kPlaces[] = {
    {&radio::RadioValues::vox, &radio_vox_subject},
    {&radio::RadioValues::processor, &radio_proc_subject},
    {&radio::RadioValues::preamp, &radio_preamp_subject},
    {&radio::RadioValues::attenuator, &radio_att_subject},
    {&radio::RadioValues::notch, &radio_notch_subject},
    {&radio::RadioValues::noise_reduction, &radio_nr_subject},
    {&radio::RadioValues::noise_blanker, &radio_nb_subject},
    {&radio::RadioValues::data, &radio_data_mode_subject},
    {&radio::RadioValues::rit, &radio_rit_status_subject},
    {&radio::RadioValues::xit, &radio_xit_status_subject},
    {&radio::RadioValues::antenna, &radio_antenna_select_subject},
    {&radio::RadioValues::filter, &radio_filter_subject},
};
}  // namespace

radio::TouchState touch_state(bool split) {
    const RadioModel &model = radio_model();
    const auto &turned = model.turned_value();
    radio::TouchState state = {
        .link = model.link() == radio::LinkMonitor::State::Connected,
        .transmitting = model.transmit().transmitting(),
        .tuning = model.transmit().tuner_active(),
        .locked = lv_subject_get_int(&radio_lock_subject) > 0,
        .cat_mode = lv_subject_get_int(&radio_mode_subject),
        .receive = static_cast<const radio::VfoState *>(lv_subject_get_pointer(&radio_vfo_consolidated_subject))->receive,
        .carrier_open = turned && turned->control == radio::Control::CwCarrier,
    };
    for (const Place &place : kPlaces) state.values.*place.value = lv_subject_get_int(place.subject);
    // Before the first frequency the split is not known either
    if (model.vfo().main_hz != 0) state.values.split = split;
    return state;
}

void show_at_once(const radio::RadioValues &values) {
    for (const Place &place : kPlaces) lv_subject_set_int(place.subject, values.*place.value);
}

void take_values_of_if() {
    const auto &data = *static_cast<const kenwood_if_data_t *>(lv_subject_get_pointer(&radio_if_data_subject));
    if (data.mode <= 0) return;  // No IF yet, or a damaged one
    lv_subject_set_int(&radio_mode_subject, data.mode);
    lv_subject_set_int(&radio_rit_status_subject, data.rit_on);
    lv_subject_set_int(&radio_xit_status_subject, data.xit_on);
}
