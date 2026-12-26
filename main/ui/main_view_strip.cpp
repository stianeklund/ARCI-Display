#include "main_view_strip.h"

#include "antenna_control.h"
#include "macro_library.h"
#include "main_screen/strip_choices.h"
#include "main_view_values.h"
#include "radio/antenna_choice.h"
#include "radio/band_choice.h"
#include "radio/bands.h"
#include "radio/choices.h"
#include "radio/radio_subjects.h"
#include "settings/macros_data.h"

using radio::ChoiceState;
using radio::Pick;
using radio::Touch;

namespace {

static_assert(radio::kExtraOption == ui::StripData::kExtra);

// It lies in the strip, with keys of its own
bool has_large_filter(Touch key) {
    return key == Touch::Notch || (key == Touch::Filter && large_filter_opens() != ui::LargeFilterOpens::Never);
}

ui::StripData tuner_strip(int tuner) {
    const bool in = radio::tuner_in(tuner);
    return {.name = "TUNER",
            .options = {{{.label = "OUT", .chosen = tuner >= 0 && !in},
                         {.label = "IN", .chosen = in},
                         {.label = "TUNE", .note = "transmits", .transmits = true}}}};
}

ui::StripData antenna_strip(int chosen, const radio::AntennaServer &server) {
    if (!server.chooses()) return ui::connector_strip(chosen);
    const auto &state = *static_cast<const antenna_system_state_t *>(lv_subject_get_pointer(&radio_antenna_state_subject));
    std::array<const char *, radio::kServerAntennas> names;
    for (size_t i = 0; i < names.size(); i++) names[i] = state.antennas[i].name;
    return ui::antenna_strip(names, chosen);
}

ui::StripData f_keys_strip(radio::FKeyCheck::Answers answers) {
    std::array<ui::FKeyMacro, ui::kFKeys> macros;
    for (int key = 0; key < ui::kFKeys; key++) {
        const radio::Macro *macro = macro_library_store().on_place(key + 1);
        if (macro != nullptr) macros[key] = {.name = macro->name, .transmits = ui::transmits(macro->command)};
    }
    return ui::f_keys_strip(macros, answers != radio::FKeyCheck::Answers::Missing);
}

ui::StripData strip_of(Touch key, const radio::Choice &choice, const ChoiceState &state) {
    switch (key) {
        case Touch::Tuner: return tuner_strip(state.touch.values.tuner);
        case Touch::Mode: return ui::mode_strip(choice.chosen, choice.extra_on);
        case Touch::Agc: return ui::agc_strip(choice.chosen);
        case Touch::NoiseReduction: return ui::noise_reduction_strip(choice.chosen);
        case Touch::NoiseBlanker: return ui::noise_blanker_strip(choice.chosen);
        case Touch::Band: return ui::band_strip(choice.chosen);
        case Touch::Antenna: return antenna_strip(choice.chosen, state.antenna_server);
        case Touch::Macros: return f_keys_strip(state.f_keys.answers);
        case Touch::Frequency: return ui::frequency_strip();
        case Touch::Filter: return has_large_filter(key) ? ui::StripData{.name = "FILTER"} : ui::filter_strip(choice.chosen);
        case Touch::Notch: return {.name = "NOTCH"};
        default: return {};
    }
}

}  // namespace

void MainViewStrip::open(Touch key, const ChoiceState &state) {
    key_ = key;
    drawn_ = meaning_in(state);
    entry_.clear();
}

bool MainViewStrip::has_level(radio::Control control) const {
    using radio::Control;
    switch (control) {
        case Control::Nr1Level:
        case Control::Nr2Speed: return key_ == Touch::NoiseReduction;
        case Control::NbLevel: return key_ == Touch::NoiseBlanker;
        case Control::Notch: return key_ && has_large_filter(*key_);
        case Control::IfShift: return key_ == Touch::Filter && has_large_filter(*key_);
        default: return false;
    }
}

bool MainViewStrip::still_offered(const ChoiceState &state) const {
    return !key_ || (choice_stays_open(*key_, state.touch) && !why_not_offered(*key_, state.touch.cat_mode));
}

void MainViewStrip::note_frequency(const radio::VfoState &vfo) {
    constexpr radio::Band k60m = radio::kBands[2];
    static_assert(k60m.cat_number < 0);
    const uint32_t hz = vfo.hz_in_use();
    if (hz >= k60m.low_hz && hz <= k60m.high_hz) last_60m_hz_ = hz;
}

MainViewStrip::Meaning MainViewStrip::meaning_in(const ChoiceState &state) const {
    if (key_ == Touch::Tuner) return {.tuning = state.touch.tuning};
    if (key_ == Touch::Macros) return {.f_keys = state.f_keys};
    if (key_ == Touch::Antenna) return {.antenna_server = state.antenna_server.chooses()};
    return {};
}

bool MainViewStrip::take_new_meaning(const ChoiceState &state) {
    const Meaning now = meaning_in(state);
    if (now == drawn_) return false;
    drawn_ = now;
    return true;
}

Pick MainViewStrip::pick(int option, ChoiceState state) {
    // A touch on what was drawn must not do what came after it: start the tuner instead of stopping it, or run another macro
    if (!key_ || meaning_in(state) != drawn_) return no_change(state);
    state.last_60m_hz = last_60m_hz_;
    if (key_ == Touch::Tuner) return pick_tuner(option, state);
    if (key_ == Touch::Frequency) return press_key(option, state);
    Pick result = radio::pick(*key_, option, state);
    result.closes |= key_ == Touch::Filter && !has_large_filter(*key_) && result.message[0] == 0;
    return result;
}

Pick MainViewStrip::pick_tuner(int option, const ChoiceState &state) const {
    constexpr Touch kOptions[] = {Touch::TunerOut, Touch::TunerIn, Touch::Tune};
    Pick result = no_change(state);
    const radio::TouchResult touched = touch(kOptions[option], state.touch);
    result.kind = touched.kind;
    result.commands = touched.commands;
    result.values = touched.values;
    result.message = refusal_text(touched.kind);
    result.closes = touched.kind == radio::TouchResult::Kind::Send;
    return result;
}

Pick MainViewStrip::press_key(int option, const ChoiceState &state) {
    if (option == ui::kSetKey) return set_frequency(entry_, state);
    if (option == ui::kDeleteKey) {
        entry_.erase();
    } else {
        entry_.type(ui::typed_character(option));
    }
    return no_change(state);
}

ui::StripData MainViewStrip::data(const ChoiceState &state) const {
    if (!key_) return {};
    const radio::Choice choice = radio::choice(*key_, state);
    ui::StripData data = strip_of(*key_, choice, state);
    for (size_t i = 0; i < data.options.size(); i++) data.options[i].available = choice.available(static_cast<int>(i));
    return data;
}
