#include "main_view_parts.h"

#include <cstdio>
#include <ctime>
#include <optional>

#include "antenna_control.h"
#include "components/passband_from_radio.h"
#include "macro_library.h"
#include "radio/filter_picture.h"
#include "radio/radio_subjects.h"
#include "radio/radio_text.h"
#include "radio/turned_text.h"
#include "radio_model.h"
#include "settings_boot.h"
#include "websocket_client.h"

namespace {
using ui::FunctionKey;
using ui::LampState;
using ui::RadioState;

constexpr int kGainMax = 255;
constexpr char kUnknown[] = "---";

int value_of(lv_subject_t &subject) { return lv_subject_get_int(&subject); }
bool is_on(lv_subject_t &subject) { return value_of(subject) > 0; }
int cat_mode() { return value_of(radio_mode_subject); }

std::optional<bool> on_if_known(lv_subject_t &subject) {
    if (value_of(subject) < 0) return {};
    return is_on(subject);
}

template <typename T>
const T &data_of(lv_subject_t &subject) {
    return *static_cast<const T *>(lv_subject_get_pointer(&subject));
}

// ---- Top panel

PassbandNotch manual_notch() {
    switch (value_of(radio_notch_subject)) {
        case NOTCH_MANUAL_NORMAL: return PassbandNotch::Normal;
        case NOTCH_MANUAL_WIDE: return PassbandNotch::Wide;
        default: return PassbandNotch::Off;
    }
}

std::optional<PassbandState> passband() {
    return passband_from_radio({
        .cat_mode = cat_mode(),
        .data_mode = is_on(radio_data_mode_subject),
        .ssb_width_shift = value_of(radio_ssb_filter_mode_subject) == 1,
        .ssb_data_width_shift = value_of(radio_ssb_data_filter_mode_subject) == 1,
        .sh_index = value_of(radio_sh_filter_subject),
        .sl_index = value_of(radio_sl_filter_subject),
        .fw_hz = value_of(radio_cw_bandwidth_subject),
        .cw_pitch_hz = value_of(radio_cw_pitch_hz_subject),
        .cw_shift_hz = value_of(radio_cw_shift_hz_subject),
        .notch = manual_notch(),
        .notch_position = value_of(radio_notch_freq_subject),
    });
}

struct Filter {
    int width_hz = -1;  // -1: not known
    ui::FilterGraph::Values graph;
};

Filter filter() {
    Filter result;
    const auto &turned = radio_model().turned_value();
    result.graph.notch_marked = turned && turned->control == radio::Control::Notch;
    result.graph.solid = is_on(radio_solid_filter_graph_subject);

    const std::optional<PassbandState> state = passband();
    if (!state) return result;
    int low = state->low_cut_hz, high = state->high_cut_hz;
    result.width_hz = high - low;
    if (state->mode == PassbandMode::Cw) {
        result.width_hz = state->cw_width_hz;
        low = state->cw_center_hz - state->cw_width_hz / 2;
        high = low + state->cw_width_hz;
    }
    const radio::FilterPicture picture = radio::filter_picture(cat_mode(), low, high);
    result.graph.low_hz = picture.low_hz;
    result.graph.high_hz = picture.high_hz;
    result.graph.full_scale_hz = picture.full_scale_hz;
    if (state->notch != PassbandNotch::Off) result.graph.notch_hz = state->notch_hz;
    result.graph.notch_wide = state->notch == PassbandNotch::Wide;
    return result;
}

ui::MeterBlock::Values meters() {
    const auto f = radio_model().meter_fractions();
    return {.signal = f.signal,
            .signal_peak = f.signal_peak,
            .power = f.power,
            .power_peak = f.power_peak,
            .alc = f.alc,
            .compression = f.compression,
            .swr = f.swr,
            // While the tuner works a high SWR is no fault
            .high_swr = f.high_swr && !radio_model().transmit().tuner_active()};
}

ui::GainPair::Values gains() {
    const auto fraction = [](int gain) { return static_cast<float>(gain) / kGainMax; };  // -1: not known
    const int af = value_of(radio_af_gain_subject);
    return {.af = fraction(af), .rf = fraction(value_of(radio_rf_gain_subject)), .muted = af == 0};
}

bool processor_works() {
    const int mode = cat_mode();
    return !radio::is_cw(mode) && radio::processor_available(mode, is_on(radio_data_mode_subject));
}

ui::TurnedValue::Track track_of(radio::TurnedText::Track track) {
    switch (track) {
        case radio::TurnedText::Track::Level: return ui::TurnedValue::Track::Level;
        case radio::TurnedText::Track::Offset: return ui::TurnedValue::Track::Offset;
        case radio::TurnedText::Track::None: break;
    }
    return ui::TurnedValue::Track::None;
}

ui::TurnedValue::Judge judge_of(radio::TurnedText::Judge judge) {
    switch (judge) {
        case radio::TurnedText::Judge::Alc: return ui::TurnedValue::Judge::Alc;
        case radio::TurnedText::Judge::Compression: return ui::TurnedValue::Judge::Compression;
        case radio::TurnedText::Judge::Swr: break;
    }
    return ui::TurnedValue::Judge::Swr;
}

ui::TurnedValue turned_value(const radio::TurnedText &text, const radio::Adjustment &adjustment) {
    ui::TurnedValue turned = {.label = text.label,
                              .short_label = text.short_label,
                              .text = text.text.data(),
                              .track = track_of(text.track),
                              .fraction = adjustment.fraction(),
                              .judge = judge_of(text.judge)};
    for (size_t i = 0; i < text.ticks.size() && i < turned.ticks.size(); i++) {
        turned.ticks[i] = {text.ticks[i].text, adjustment.fraction_of(text.ticks[i].value)};
    }
    return turned;
}

// ---- Frequencies

int offset_hz() { return data_of<kenwood_if_data_t>(radio_if_data_subject).rit_xit_frequency; }

// Only what goes to the antenna or the ear now: XIT on transmit, RIT on the VFO that receives
uint32_t with_offset(const radio::VfoView::Shown &shown) {
    if (shown.main_hz == 0) return 0;
    const radio::Vfo receive = data_of<radio::VfoState>(radio_vfo_consolidated_subject).receive;
    const char receive_letter = receive == radio::Vfo::A ? 'A' : receive == radio::Vfo::B ? 'B' : 'M';
    const bool transmit = radio_model().transmit().transmitting();
    const bool added = transmit ? is_on(radio_xit_status_subject)
                                : is_on(radio_rit_status_subject) && shown.main_vfo == receive_letter;
    return shown.main_hz + (added ? offset_hz() : 0);
}

std::array<char, 12> split_offset() {
    const auto &state = data_of<radio::VfoState>(radio_vfo_consolidated_subject);
    // Right after the touch the radio has not named the transmit VFO yet: it is the other one
    const bool receive_on_a = state.receive == radio::Vfo::A;
    return receive_on_a ? radio::split_offset_text(state.a_hz, state.b_hz) : radio::split_offset_text(state.b_hz, state.a_hz);
}

// ---- Lamps

LampState lamp(bool on) { return on ? LampState::On : LampState::Off; }

// Works on receive only
LampState receive_lamp(lv_subject_t &subject) {
    if (!is_on(subject)) return LampState::Off;
    return radio_model().transmit().transmitting() ? LampState::OnWithoutEffect : LampState::On;
}

LampState tuner_lamp() {
    if (radio_model().transmit().tuner_active()) return LampState::Busy;
    return lamp(radio::tuner_in(value_of(radio_at_status_subject)));
}

bool transverter_on() {
    const auto &menu = data_of<transverter_ex056_data_t>(radio_transverter_ex056_subject);
    return is_on(radio_transverter_enabled_subject) || (menu.valid && menu.enabled);
}

char filter_name() {
    constexpr char kNames[] = {'\0', 'A', 'B'};
    const int value = value_of(radio_filter_subject);
    return value > 0 && value < static_cast<int>(std::size(kNames)) ? kNames[value] : '\0';
}

const char *noise_reduction_word() {
    constexpr const char *kWords[] = {nullptr, "NR1", "NR2"};
    const int value = value_of(radio_nr_subject);
    return value > 0 && value < static_cast<int>(std::size(kWords)) ? kWords[value] : nullptr;
}

const char *noise_blanker_word() {
    constexpr const char *kWords[] = {nullptr, "NB1", "NB2", "NB3"};
    const int value = value_of(radio_nb_subject);
    return value > 0 && value < static_cast<int>(std::size(kWords)) ? kWords[value] : nullptr;
}

// ---- Antenna

using AntennaText = std::array<char, ANTENNA_NAME_MAX_LENGTH + 4>;

AntennaText antenna_text() {
    AntennaText text = {};
    const AntennaSwitch server = antenna_switch();
    const int port = value_of(radio_antenna_select_subject);  // 0 is ANT 1
    if (!server.in_use) {
        std::snprintf(text.data(), text.size(), "%s", port < 0 ? kUnknown : port == 1 ? "2" : "1");
        return text;
    }
    const auto &state = data_of<antenna_system_state_t>(radio_antenna_state_subject);
    const int active = state.active_antenna;
    const char *name = !server.connected ? "\u2013"
                       : !state.reported ? kUnknown
                       : active == 0     ? "NONE"
                                         : antenna_get_name(static_cast<uint8_t>(active));
    // The server is on ANT 1, so ANT 2 has to be told
    std::snprintf(text.data(), text.size(), "%s%s", port == 1 ? "2 " : "", name);
    return text;
}
}  // namespace

ui::RadioState radio_state() {
    using Link = radio::LinkMonitor::State;
    switch (radio_model().link()) {
        case Link::RadioOff: return RadioState::Off;
        case Link::Unknown:  // Nothing on the screen is true yet, as without a link
        case Link::Lost: return RadioState::NoLink;
        case Link::Connected: break;
    }
    return radio_model().transmit().transmitting() ? RadioState::Transmit : RadioState::Receive;
}

void show_top(ui::MainScreen &screen, bool strip_open) {
    const auto clock = radio::clock_text(std::time(nullptr));
    const Filter now = filter();
    const auto width = radio::filter_width_text(now.width_hz);

    radio::TurnedText turned_text;
    ui::TurnedValue turned;
    const auto &adjustment = radio_model().turned_value();
    if (adjustment) {
        turned_text = radio::turned_text(*adjustment);
        turned = turned_value(turned_text, *adjustment);
    }

    screen.show_top({
        .radio = radio_state(),
        .meters_at_top = static_cast<ui::MetersAtTop>(lv_subject_get_int(&radio_meters_at_top_subject)),
        .processor = processor_works() && is_on(radio_proc_subject),
        .meters = meters(),
        .clock = clock.data(),
        .filter = {.name = filter_name(), .width_text = width.data(), .graph = now.graph},
        .gains = gains(),
        .turned = adjustment ? &turned : nullptr,
        .strip_open = strip_open,
    });
}

void show_field(ui::MainScreen &screen, std::optional<bool> split, bool strip_open) {
    const radio::VfoView::Shown &shown = radio_model().vfo();
    screen.show_field({
        .radio = radio_state(),
        .split = split.value_or(false),
        .locked = is_on(radio_lock_subject),
        .strip_open = strip_open,
        .main_hz = with_offset(shown),
        .second_hz = shown.second_hz,
        .main_vfo = shown.main_vfo,
        .second_vfo = shown.second_vfo,
        .second_shown = shown.second_hz != 0 && shown.main_vfo != 'M',
        .step_digit = is_on(radio_fine_step_subject) ? 0 : 1,
        .memory_channel = shown.memory_channel,
        .memory_name = shown.memory_name_known ? shown.memory_name.data() : "",
    });
}

void show_functions(ui::MainScreen &screen, bool strip_open) {
    const int mode = cat_mode();
    const bool cw = radio::is_cw(mode), mode_known = mode > 0;
    ui::FunctionRowValues values = {.radio = radio_state(), .strip_open = strip_open};
    values[FunctionKey::Vox] = {lamp(is_on(radio_vox_subject)), cw ? "BK-IN" : nullptr};
    values[FunctionKey::Xvtr] = {lamp(transverter_on())};
    values[FunctionKey::Tuner] = {tuner_lamp()};
    if (cw) {
        values[FunctionKey::Proc] = {LampState::Off, "CARR"};
    } else {
        values[FunctionKey::Proc] = {mode_known && !processor_works() ? LampState::Blocked : lamp(is_on(radio_proc_subject))};
    }
    values[FunctionKey::Preamp] = {receive_lamp(radio_preamp_subject)};
    values[FunctionKey::Attenuator] = {receive_lamp(radio_att_subject)};
    if (mode_known && !radio::notch_available(mode)) {
        values[FunctionKey::Notch] = {LampState::Blocked};
    } else {
        values[FunctionKey::Notch] = {receive_lamp(radio_notch_subject),
                                      value_of(radio_notch_subject) == NOTCH_AUTO ? "A.NOTCH" : nullptr};
    }
    values[FunctionKey::NoiseReduction] = {receive_lamp(radio_nr_subject), noise_reduction_word()};
    values[FunctionKey::NoiseBlanker] = {receive_lamp(radio_nb_subject), noise_blanker_word()};
    screen.show_functions(values);
}

void show_bottom(ui::MainScreen &screen, std::optional<bool> split) {
    const int mode = cat_mode(), agc = value_of(radio_agc_subject);
    const AntennaText antenna = antenna_text();
    const auto split_text = split_offset();
    const auto offset = radio::offset_text(offset_hz());
    // Where the mode has no DATA the radio refuses the question, and DATA is off
    const bool data_available = radio::data_available(mode);
    screen.show_bottom({
        .radio = radio_state(),
        .mode = radio::mode_name(mode),
        .band = radio::band_name(with_offset(radio_model().vfo())),
        .agc = agc < 0 ? kUnknown : radio::agc_name(agc),
        .antenna = antenna.data(),
        .data_available = data_available,
        .data = mode > 0 && !data_available ? false : on_if_known(radio_data_mode_subject),
        .split = split,
        .rit = on_if_known(radio_rit_status_subject),
        .xit = on_if_known(radio_xit_status_subject),
        .split_offset = split_text.data(),
        .offset = offset.data(),
    });
}

void show_key_names(ui::MainScreen &screen) {
    ui::KeyNamesValues values = {.radio = radio_state()};
    for (size_t i = 0; i < values.names.size(); i++) {
        const radio::Macro *macro = macro_library_store().on_place(static_cast<int>(i) + 1);
        values.names[i] = macro != nullptr ? macro->name : nullptr;
    }
    screen.show_key_names(values);
}

void show_strip(ui::MainScreen &screen, std::optional<radio::Touch> choice) {
    if (!choice) {
        screen.show_strip({});
        return;
    }
    const int tuner = value_of(radio_at_status_subject);
    const bool in = radio::tuner_in(tuner);
    screen.show_strip({.name = "TUNER",
                       .options = {{{.label = "OUT", .chosen = tuner >= 0 && !in},
                                    {.label = "IN", .chosen = in},
                                    {.label = "TUNE", .note = "transmits", .transmits = true}}}});
}

radio::Touch touch_of_option(int option) {
    constexpr radio::Touch kTuner[] = {radio::Touch::TunerOut, radio::Touch::TunerIn, radio::Touch::Tune};
    return kTuner[option];
}

AntennaSwitch antenna_switch() {
    return {.in_use = settings_in_use().antenna_switch_enabled, .connected = websocket_client_is_connected()};
}
