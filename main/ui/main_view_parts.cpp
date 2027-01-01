#include "main_view_parts.h"

#include <cstdio>
#include <ctime>
#include <optional>

#include "antenna_control.h"
#include "link_fault.h"
#include "macro_library.h"
#include "radio/choices.h"
#include "radio/radio_subjects.h"
#include "radio/radio_text.h"
#include "radio/turned_text.h"
#include "radio_model.h"
#include "remote_built.h"
#include "settings_boot.h"
#include "websocket_client.h"

namespace {
using ui::FunctionKey;
using ui::LampState;
using ui::RadioState;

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

int width_of(const radio::FilterView &view) { return view.known() ? view.width_hz : -1; }

ui::FilterGraph::Values small_filter(const MainViewFilter &filter, const radio::FilterView &view) {
    ui::FilterGraph::Values graph = {.solid = is_on(radio_solid_filter_graph_subject)};
    graph.notch_marked = filter.active() == radio::FilterControl::Notch;
    if (!view.known()) return graph;
    graph.low_hz = view.low_hz;
    graph.high_hz = view.high_hz;
    graph.full_scale_hz = radio::small_picture_end_hz(view.kind);
    if (filter.listening()) {
        // The listening filter can be higher than the radio's of this kind. That one stands behind it
        if (view.high_hz > graph.full_scale_hz) graph.full_scale_hz = view.high_hz > 3600 ? 5000 : 3600;
        const radio::FilterView radio = filter_view(filter.readings());
        graph.radio_low_hz = radio.low_hz;
        graph.radio_high_hz = radio.high_hz;
    }
    graph.notch_hz = manual_notch_hz(filter.readings());
    graph.notch_wide = filter.readings().notch == NOTCH_MANUAL_WIDE;
    return graph;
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

// The value for the hand, with its text. Without a value where another place on the screen shows it
struct Turned {
    std::optional<radio::TurnedText> text;
    ui::TurnedValue value;

    explicit Turned(const MainViewFilter &filter);
};

Turned::Turned(const MainViewFilter &filter) {
    const auto &adjustment = radio_model().turned_value();
    if (const auto control = filter.active()) {  // Newer than the one of the console, or the same
        // Not the radio's value while the pictures are of the listening filter. The notch is the radio's either way
        const bool radios = !filter.listening() || control == radio::FilterControl::Notch;
        if (!filter.large() && radios) text = radio::turned_text(filter.readings(), *control);
    } else if (adjustment) {
        text = radio::turned_text(*adjustment);
    }
    if (!text) return;
    value = {.label = text->label,
             .short_label = text->short_label,
             .text = text->text.data(),
             .track = track_of(text->track),
             .judge = judge_of(text->judge)};
    if (text->track == radio::TurnedText::Track::None) return;
    value.fraction = adjustment->fraction();
    for (size_t i = 0; i < text->ticks.size() && i < value.ticks.size(); i++) {
        value.ticks[i] = {text->ticks[i].text, adjustment->fraction_of(text->ticks[i].value)};
    }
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


// The texts are kept here
struct Shifts {
    explicit Shifts(std::optional<bool> split)
        : split_text(split_offset()), text(radio::offset_text(offset_hz())), split(split) {}

    ui::ShiftValues values() const {
        return {.split = split,
                .rit = on_if_known(radio_rit_status_subject),
                .xit = on_if_known(radio_xit_status_subject),
                .split_offset = split_text.data(),
                .offset = text.data()};
    }

    std::array<char, 12> split_text;
    decltype(radio::offset_text(0)) text;
    std::optional<bool> split;
};

// ---- Lamps

LampState lamp(bool on) { return on ? LampState::On : LampState::Off; }

// Works on receive only
LampState receive_lamp(lv_subject_t &subject) {
    if (!is_on(subject)) return LampState::Off;
    return radio_model().transmit().transmitting() ? LampState::OnWithoutEffect : LampState::On;
}

LampState tuner_lamp() {
    if (radio_model().transmit().tuner_active()) return LampState::Busy;
    return lamp(radio::tuner_on(value_of(radio_at_status_subject)));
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

// with_ant: when the number stands alone, without the word above or before it
AntennaText antenna_text(bool with_ant) {
    AntennaText text = {};
    const int port = value_of(radio_antenna_select_subject);  // 0 is ANT 1
    if (!antenna_switch().chooses()) {
        std::snprintf(text.data(), text.size(), "%s%s", with_ant && port >= 0 ? "ANT " : "", port < 0 ? kUnknown : port == 1 ? "2" : "1");
        return text;
    }
    const auto &state = data_of<antenna_system_state_t>(radio_antenna_state_subject);
    const int active = state.active_antenna;
    const char *name = !state.reported ? kUnknown
                       : active == 0   ? "NONE"
                                       : state.antennas[active - 1].name;
    // The server is on ANT 1, so ANT 2 has to be told
    std::snprintf(text.data(), text.size(), "%s%s", port == 1 ? "2 " : "", name);
    return text;
}

// split: as the SPLIT lamp has it, so that both change together
bool second_vfo_shown(std::optional<bool> split) {
    const radio::VfoView::Shown &shown = radio_model().vfo();
    if (shown.second_hz == 0 || shown.main_vfo == 'M') return false;
    const auto choice = static_cast<ui::SecondVfoShown>(value_of(radio_second_vfo_shown_subject));
    return choice == ui::SecondVfoShown::Always || split.value_or(false);
}
}  // namespace

ui::RadioState radio_state() {
    // Also before ARCI is first heard: nothing on the screen is true then. And before a radio that is off: with the
    // call to the radio unit down, what was said of it is no longer known
    if (link_fault() != LinkFault::None) return RadioState::NoLink;
    if (radio_model().link() == radio::LinkMonitor::State::RadioOff) return RadioState::Off;
    return radio_model().transmit().transmitting() ? RadioState::Transmit : RadioState::Receive;
}

ui::KeyNamesShown key_names_shown() { return static_cast<ui::KeyNamesShown>(value_of(radio_key_names_shown_subject)); }

ui::Waterfall waterfall_shown() {
    return kRemoteBuilt ? static_cast<ui::Waterfall>(value_of(radio_waterfall_subject)) : ui::Waterfall::Off;
}

ui::MetersAtTop meters_at_top() { return static_cast<ui::MetersAtTop>(value_of(radio_meters_at_top_subject)); }

ui::DeckSize deck_size() { return static_cast<ui::DeckSize>(value_of(radio_deck_size_subject)); }

void show_top(ui::MainScreen &screen, const MainViewFilter &filter, bool strip_open) {
    const auto clock = radio::clock_text(std::time(nullptr));
    const radio::FilterView view = filter.view();
    const auto width = radio::filter_width_text(width_of(view));
    const Turned turned(filter);
    static_assert(std::tuple_size_v<ui::BesideBlock::History> == radio::SignalHistory::kColumns);
    const auto &sent = radio_model().last_transmission();
    const radio::MeterWords power = sent ? radio::power_words(sent->power) : radio::MeterWords{"\xE2\x80\x93"};
    const radio::MeterWords swr = radio::swr_words(sent ? sent->swr : radio::LastTransmission::kNone);

    screen.show_top({
        .radio = radio_state(),
        .remote_lost = link_fault() == LinkFault::RemoteLost,
        .meters_at_top = meters_at_top(),
        .processor = processor_works() && is_on(radio_proc_subject),
        .meters = meters(),
        .clock = clock.data(),
        .filter = {.name = filter_name(),
                   .width_text = width.data(),
                   .graph = small_filter(filter, view),
                   .listening = filter.listening()},
        .beside = {.kind = static_cast<ui::BesideFilter>(value_of(radio_beside_filter_subject)),
                   .history = radio_model().signal_history(),
                   .power = power.data(),
                   .swr = swr.data()},
        .muted = value_of(radio_af_gain_subject) == 0,
        .turned = turned.text ? &turned.value : nullptr,
        .large_filter_open = filter.large(),
        .macros_key = key_names_shown() == ui::KeyNamesShown::TouchKey,
        .strip_open = strip_open,
    });
}

void show_meters(ui::MainScreen &screen) { screen.show_meters(meters()); }

void show_field(ui::MainScreen &screen, std::optional<bool> split, const char *typed, bool strip_open) {
    const radio::VfoView::Shown &shown = radio_model().vfo();
    const Shifts shifts(split);
    screen.show_field({
        .radio = radio_state(),
        .shifts = shifts.values(),
        .locked = is_on(radio_lock_subject),
        .strip_open = strip_open,
        .main_hz = with_offset(shown),
        .second_hz = shown.second_hz,
        .main_vfo = shown.main_vfo,
        .second_vfo = shown.second_vfo,
        .second_shown = second_vfo_shown(split),
        .memory_channel = shown.memory_channel,
        .memory_name = shown.memory_name_known ? shown.memory_name.data() : "",
        .typed = typed,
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
    if (radio::why_not_offered(radio::Touch::Notch, mode)) {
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
    const auto antenna_touch = static_cast<ui::AntennaTouch>(value_of(radio_antenna_touch_subject));
    const bool line = ui::has_bottom_line(key_names_shown(), waterfall_shown(), deck_size());
    const AntennaText antenna = antenna_text(antenna_touch == ui::AntennaTouch::TouchKey && !line);
    const Shifts shifts(split);
    // Where the mode has no DATA, the last known value says nothing about it
    const bool data_on = radio::data_available(mode) && on_if_known(radio_data_mode_subject).value_or(false);
    screen.show_bottom({
        .radio = radio_state(),
        .mode = radio::mode_name(mode),
        .band = radio::band_name(with_offset(radio_model().vfo())),
        .agc = agc < 0 ? kUnknown : radio::agc_name(agc),
        .antenna = antenna.data(),
        .antenna_touch = antenna_touch,
        .data_on = data_on,
        .agc_available = !radio::why_not_offered(radio::Touch::Agc, mode),
        .shifts = shifts.values(),
    });
}

void show_key_names(ui::MainScreen &screen) {
    ui::KeyNamesValues values = {.radio = radio_state()};
    const auto name_on = [](int place) {
        const radio::Macro *macro = macro_library_store().on_place(place);
        return macro != nullptr ? macro->name : nullptr;
    };
    for (int i = 0; i < ui::KeyNamesValues::kKeys; i++) {
        values.pressed[i] = name_on(i + 1);
        values.held[i] = name_on(i + 1 + ui::KeyNamesValues::kKeys);
    }
    screen.show_key_names(values);
}

AntennaSwitch antenna_switch() {
    return {.in_use = settings_in_use().antenna_switch_enabled, .connected = websocket_client_is_connected()};
}
