#include "main_view_strip.h"

#include <algorithm>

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
#include "settings_boot.h"
#include "widgets/knob_mark.h"

using radio::ChoiceState;
using radio::Pick;
using radio::Touch;

namespace {

static_assert(radio::kExtraOption == ui::StripData::kExtra);
constexpr int kNotchKeys = 4;

ui::StripData tuner_strip(int tuner) {
    const bool on = radio::tuner_on(tuner);
    return {.name = "TUNER",
            .options = {{{.label = "OFF", .chosen = tuner >= 0 && !on},
                         {.label = "ON", .chosen = on},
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
        // The large filter lies in these two, with keys of its own
        case Touch::Filter: return {.name = "FILTER"};
        case Touch::Notch: return {.name = "NOTCH"};
        case Touch::Waterfall: return {.name = "WATERFALL"};  // The sound strip lies in it
        default: return {};
    }
}

}  // namespace

void MainViewStrip::open(Touch key, const ChoiceState &state) {
    key_ = key;
    marked_.reset();
    drawn_ = meaning_in(state);
    entry_.clear();
}

bool MainViewStrip::has_level(radio::Control control) const {
    using radio::Control;
    switch (control) {
        case Control::Nr1Level:
        case Control::Nr2Speed: return key_ == Touch::NoiseReduction;
        case Control::NbLevel: return key_ == Touch::NoiseBlanker;
        case Control::Notch: return key_ == Touch::Notch || key_ == Touch::Filter;
        case Control::IfShift: return key_ == Touch::Filter;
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
    marked_.reset();
    return true;
}

bool MainViewStrip::chooses_by_turning() const {
    return key_ == Touch::NoiseReduction || key_ == Touch::NoiseBlanker || key_ == Touch::Notch || key_ == Touch::Agc;
}

// Past the last option to the first and back. Those that can do nothing now have no place
void MainViewStrip::turn(int clicks, const ChoiceState &state) {
    if (!takes_knob()) return;
    const radio::Choice choice = radio::choice(*key_, state);
    const ui::StripData strip = strip_of(*key_, choice, state);
    std::array<int, ui::StripData::kMaxOptions + 1> places;
    int count = 0, at = -1;
    const auto add = [&](int option, bool chosen) {
        if (marked_ ? option == *marked_ : chosen) at = count;
        places[count++] = option;
    };
    for (int option = 0; option < ui::StripData::kMaxOptions; option++) {
        // The keys of the notch are those of the large filter
        const bool there = key_ == Touch::Notch       ? option < kNotchKeys
                           : key_ == Touch::Waterfall ? option < ui::kSoundKeys
                                                      : strip.options[option].label != nullptr;
        const bool empty = key_ == Touch::Macros && (state.f_keys.with_macro >> option & 1) == 0;
        if (there && !empty && choice.available(option)) add(option, strip.options[option].chosen || option == choice.chosen);
    }
    if (strip.extra.label != nullptr) add(ui::StripData::kExtra, false);
    if (count == 0) return;
    if (at < 0 && clicks < 0) at = 0;  // To the left comes the last one first
    marked_ = places[ui::wrapped(at + clicks, count)];
}

Pick MainViewStrip::pick(int option, ChoiceState state) {
    // A touch on what was drawn must not do what came after it: start the tuner instead of stopping it, or run another macro
    if (!key_ || meaning_in(state) != drawn_) return no_change(state);
    state.last_60m_hz = last_60m_hz_;
    if (key_ == Touch::Tuner) return pick_tuner(option, state);
    if (key_ == Touch::Frequency) return press_key(option, state);
    if (key_ == Touch::Waterfall) return press_sound_key(option, state);
    return radio::pick(*key_, option, state);
}

Pick MainViewStrip::pick_tuner(int option, const ChoiceState &state) const {
    constexpr Touch kOptions[] = {Touch::TunerOff, Touch::TunerOn, Touch::Tune};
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

// The display's own settings: they are changed here and saved, and nothing is sent
Pick MainViewStrip::press_sound_key(int option, const ChoiceState &state) {
    using ui::SoundKey;
    ui::SoundStripData now = sound_data();
    switch (static_cast<SoundKey>(option)) {
        case SoundKey::GainDown: now.gain_db = std::max(now.gain_db - 1, -ui::kSoundGainMost); break;
        case SoundKey::GainUp: now.gain_db = std::min(now.gain_db + 1, ui::kSoundGainMost); break;
        case SoundKey::ContrastDown: now.contrast = std::max(now.contrast - 1, 0); break;
        case SoundKey::ContrastUp: now.contrast = std::min(now.contrast + 1, ui::kSoundContrastMost); break;
        case SoundKey::Averaging:
            now.averaging = static_cast<ui::SoundAveraging>((static_cast<int>(now.averaging) + 1) % 4);
            break;
        case SoundKey::Flatten:
            now.flatten = ui::kSoundFlattens[(ui::sound_flatten_place(now.flatten) + 1) % std::size(ui::kSoundFlattens)];
            break;
        case SoundKey::Speed:
            now.speed = ui::kSoundSpeeds[(ui::sound_speed_place(now.speed) + 1) % std::size(ui::kSoundSpeeds)];
            break;
        case SoundKey::Defaults: now = {}; break;
    }
    user_settings_t &settings = settings_in_use();
    // The colors and the noise cleaning are not in the strip, and DEFAULTS sets them back too
    if (static_cast<SoundKey>(option) == SoundKey::Defaults) {
        settings.sound_colors = ui::SoundColors::Blue;
        lv_subject_set_int(&radio_sound_colors_subject, 0);
        settings.sound_cleaning = ui::SoundCleaning::Off;
        lv_subject_set_int(&radio_sound_cleaning_subject, 0);
    }
    settings.sound_gain_db = static_cast<int8_t>(now.gain_db);
    settings.sound_contrast = static_cast<uint8_t>(now.contrast);
    settings.sound_averaging = now.averaging;
    settings.sound_flatten = now.flatten;
    settings.sound_speed = now.speed;
    lv_subject_set_int(&radio_sound_gain_subject, now.gain_db);
    lv_subject_set_int(&radio_sound_contrast_subject, now.contrast);
    lv_subject_set_int(&radio_sound_averaging_subject, static_cast<int>(now.averaging));
    lv_subject_set_int(&radio_sound_flatten_subject, static_cast<int>(now.flatten));
    lv_subject_set_int(&radio_sound_speed_subject, static_cast<int>(now.speed));
    settings_in_use_save();  // Written after a second of rest, so a held key does not wear the flash
    return no_change(state);
}

ui::SoundStripData MainViewStrip::sound_data() const {
    if (key_ != Touch::Waterfall) return {};
    return {.open = true,
            .gain_db = lv_subject_get_int(&radio_sound_gain_subject),
            .contrast = lv_subject_get_int(&radio_sound_contrast_subject),
            .averaging = static_cast<ui::SoundAveraging>(lv_subject_get_int(&radio_sound_averaging_subject)),
            .flatten = static_cast<ui::SoundFlatten>(lv_subject_get_int(&radio_sound_flatten_subject)),
            .speed = static_cast<ui::SoundSpeed>(lv_subject_get_int(&radio_sound_speed_subject)),
            .marked = marked_.value_or(-1)};
}

ui::StripData MainViewStrip::data(const ChoiceState &state) const {
    if (!key_) return {};
    const radio::Choice choice = radio::choice(*key_, state);
    ui::StripData data = strip_of(*key_, choice, state);
    for (size_t i = 0; i < data.options.size(); i++) data.options[i].available = choice.available(static_cast<int>(i));
    if (marked_) (*marked_ == ui::StripData::kExtra ? data.extra : data.options[*marked_]).marked = true;
    return data;
}
