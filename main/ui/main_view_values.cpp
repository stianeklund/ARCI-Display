#include "main_view_values.h"

#include "lvgl.h"
#include "macro_library.h"
#include "main_screen/strip_choices.h"
#include "radio/antenna_choice.h"
#include "radio/radio_subjects.h"
#include "radio_model.h"
#include "settings_boot.h"
#include "websocket_client.h"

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
    {&radio::RadioValues::tuner, &radio_at_status_subject},
};

template <typename T>
const T &data_of(lv_subject_t &subject) {
    return *static_cast<const T *>(lv_subject_get_pointer(&subject));
}

int value_of(lv_subject_t &subject) { return lv_subject_get_int(&subject); }
// Of the subjects that are 0 until the radio has told the value
int known(lv_subject_t &subject) { return value_of(subject) > 0 ? value_of(subject) : -1; }

radio::TransverterOffset offset_in_use() {
    const auto &menu = data_of<transverter_ex056_data_t>(radio_transverter_ex056_subject);
    const auto &xo = data_of<transverter_xo_data_t>(radio_transverter_xo_subject);
    radio::TransverterReport report = {.arci_adds = value_of(radio_transverter_enabled_subject) > 0,
                                       .display_adds = settings_in_use().xvtr_offset_mix_enabled};
    if (menu.valid) report.menu_on = menu.enabled;
    if (xo.valid) {
        report.xo_hz = xo.offset_frequency;
        report.xo_minus = !xo.direction_plus;
    }
    return radio::transverter_offset(report);
}

radio::AntennaServer antenna_server() {
    const auto &state = data_of<antenna_system_state_t>(radio_antenna_state_subject);
    radio::AntennaServer server = {.in_use = settings_in_use().antenna_switch_enabled,
                                   .connected = websocket_client_is_connected(),
                                   .active = state.reported ? state.active_antenna : 0};
    static_assert(MAX_ANTENNA_RELAYS == radio::kServerAntennas);
    for (int i = 0; i < radio::kServerAntennas; i++) server.available |= (state.reported && state.antennas[i].available) << i;
    return server;
}

radio::FKeys f_keys() {
    const radio::MacroStore &macros = macro_library_store();
    radio::FKeys keys = {.changes = macros.key_changes(), .answers = macro_library_f_key_answers()};
    for (int key = 0; key < ui::kFKeys; key++) keys.with_macro |= (macros.on_place(key + 1) != nullptr) << key;
    return keys;
}
}  // namespace

radio::TouchState touch_state(std::optional<bool> split) {
    const RadioModel &model = radio_model();
    const auto &turned = model.turned_value();
    radio::TouchState state = {
        .link = model.link() == radio::LinkMonitor::State::Connected,
        .transmitting = model.transmit().transmitting(),
        .transmit_known = model.transmit_known(),
        .tuning = model.transmit().tuner_active(),
        .locked = value_of(radio_lock_subject) > 0,
        .cat_mode = value_of(radio_mode_subject),
        .receive = data_of<radio::VfoState>(radio_vfo_consolidated_subject).receive,
        .carrier_open = turned && turned->control == radio::Control::CwCarrier,
    };
    for (const Place &place : kPlaces) state.values.*place.value = lv_subject_get_int(place.subject);
    if (split) state.values.split = *split;
    return state;
}

radio::ChoiceState choice_state(std::optional<bool> split) {
    return {.touch = touch_state(split),
            .vfo = data_of<radio::VfoState>(radio_vfo_consolidated_subject),
            .agc = value_of(radio_agc_subject),
            .offset = offset_in_use(),
            .antenna_server = antenna_server(),
            .f_keys = f_keys()};
}

radio::FilterReadings filter_readings() {
    return {.cat_mode = value_of(radio_mode_subject),
            .data = value_of(radio_data_mode_subject) > 0,
            .width_shift = value_of(radio_ssb_filter_mode_subject) == 1,
            .data_width_shift = value_of(radio_ssb_data_filter_mode_subject) == 1,
            .filter = known(radio_filter_subject),
            .sh = value_of(radio_sh_filter_subject),
            .sl = value_of(radio_sl_filter_subject),
            .fw_hz = known(radio_cw_bandwidth_subject),
            .pitch_hz = value_of(radio_cw_pitch_hz_subject),
            .shift_hz = known(radio_cw_shift_hz_subject),
            .notch = value_of(radio_notch_subject),
            .notch_position = value_of(radio_notch_freq_subject)};
}

ui::LargeFilterOpens large_filter_opens() {
    return static_cast<ui::LargeFilterOpens>(value_of(radio_large_filter_opens_subject));
}

void show_at_once(const radio::RadioValues &values) {
    for (const Place &place : kPlaces) lv_subject_set_int(place.subject, values.*place.value);
}

void show_at_once(const radio::Pick &pick) {
    show_at_once(pick.values);
    lv_subject_set_int(&radio_agc_subject, pick.agc);
    lv_subject_set_int(&radio_mode_subject, pick.cat_mode);
}

void take_values_of_if() {
    const auto &data = data_of<kenwood_if_data_t>(radio_if_data_subject);
    if (data.mode <= 0) return;  // No IF yet, or a damaged one
    lv_subject_set_int(&radio_mode_subject, data.mode);
    lv_subject_set_int(&radio_rit_status_subject, data.rit_on);
    lv_subject_set_int(&radio_xit_status_subject, data.xit_on);
}
