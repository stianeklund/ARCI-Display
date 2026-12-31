#include <cstring>

#include "main_screen/strip_choices.h"
#include "states.h"

namespace {

ui::StripData tuner(bool on) {
    return {.name = "TUNER",
            .options = {{{.label = "OFF", .chosen = !on},
                         {.label = "ON", .chosen = on},
                         {.label = "TUNE", .note = "transmits", .transmits = true}}}};
}

constexpr int kUsb = 1, kCw = 2, kCwReverse = 3, kFsk = 4, kFskReverse = 5;

ui::StripData some_not_available() {
    ui::StripData data = ui::mode_strip(kUsb, false);
    for (const int option : {kCwReverse, kFsk, kFskReverse}) data.options[option].available = false;
    return data;
}

ui::StripData longest_names() {
    return {.name = "ANTENNA",
            .options = {{{.label = "Triband"},
                         {.label = "Inverted V", .chosen = true},
                         {.label = "Fan Dipole"},
                         {.label = "Vertical"},
                         {.label = "DXC"},
                         {.label = "Inverted L"},
                         {.label = "Long wire to the north"},
                         {.label = "Kortb\u00f8lge \u00d8stfold"}}}};
}

// Two of the eight are not available
ui::StripData antennas() {
    static constexpr const char *kNames[] = {"Triband", "Inverted V", "Fan Dipole", "Vertical",
                                             "DXC", "Inverted L", "Long wire to the north", "Kortb\u00f8lge \u00d8stfold"};
    ui::StripData data = ui::antenna_strip(kNames, 0);
    for (const int option : {0, 1, 2, 3, 4, 5, 6, 7}) data.options[option].available = option != 3 && option != 5;
    return data;
}

ui::StripData f_keys() {
    return ui::f_keys_strip(std::array<ui::FKeyMacro, ui::kFKeys>{{{"20M FT8"}, {"10M FT8"}, {"30M CW"}, {"CQ CALL", true}, {"TNX 73", true}, {}}}, true);
}
ui::StripData f_keys_with_long_names() {
    return ui::f_keys_strip(std::array<ui::FKeyMacro, ui::kFKeys>{{{"CQ CONTEST LONG ONE", true},
                                                                  {"ANTENNA TUNING AND 40M FT8 DATA"},
                                                                  {"WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW"},
                                                                  {"MEMORY KEYER FOUR", true},
                                                                  {},
                                                                  {"SPLIT UP FIVE"}}}, true);
}
// Those of before, until ARCI has told what they are now
ui::StripData f_keys_not_told(bool answers) {
    ui::StripData data = f_keys();
    if (!answers) data.name = "NO ANSWER";
    for (ui::StripOption &option : data.options) option.available = false;
    return data;
}

ui::StripData band(const char *meters) {
    ui::StripData data = ui::band_strip(-1);
    for (ui::StripOption &option : data.options) option.chosen = option.label != nullptr && std::strcmp(option.label, meters) == 0;
    return data;
}

struct State {
    const char *name;
    ui::StripData data;
};

}  // namespace

ui::StripData strip_state(const char *state) {
    static const State kStates[] = {
        {"Choose_mode", ui::mode_strip(kUsb, false)},
        {"Choose_mode_refused_when_locked", ui::mode_strip(kUsb, false)},
        {"Choose_mode_with_DATA_on", ui::mode_strip(kUsb, true)},
        {"Choose_mode_in_CW", ui::mode_strip(kCw, {})},
        {"Choose_mode_with_some_not_available", some_not_available()},
        {"Choose_AGC", ui::agc_strip(0)},
        {"Choose_AGC_on_transmit", ui::agc_strip(0)},
        {"Choose_AGC_turn_low_cut", ui::agc_strip(0)},
        {"Choose_AGC_on_transmit_turn_low_cut", ui::agc_strip(0)},
        {"Choose_NR", ui::noise_reduction_strip(1)},
        {"Choose_NR_off", ui::noise_reduction_strip(0)},
        {"Choose_NB", ui::noise_blanker_strip(1)},
        {"Choose_longest_names", longest_names()},
        {"Choose_antenna", antennas()},
        {"Choose_ANT_1_or_2", ui::connector_strip(1)},
        {"Choose_F_key", f_keys()},
        {"Choose_F_key_refused_when_locked", f_keys()},
        {"Choose_F_key_while_asked", f_keys_not_told(true)},
        {"Choose_F_key_without_an_answer", f_keys_not_told(false)},
        {"Choose_F_key_with_long_names", f_keys_with_long_names()},
        {"Choose_band", band("20")},
        {"Choose_band_refused_on_air", band("20")},
    };
    for (const State &one : kStates) {
        if (std::strcmp(one.name, state) == 0) return one.data;
    }
    if (std::strncmp(state, "Choose_band_", 12) == 0) return band(state + 12);  // Each band by its name
    if (std::strncmp(state, "Type_a_frequency", 16) == 0) return ui::frequency_strip();
    if (sound_strip_state(state).open) return {.name = "WATERFALL"};
    // The large filter lies in the frame of the strip
    if (large_filter_state(state).form == ui::LargeFilterData::Form::Filter) return {.name = "FILTER"};
    if (large_filter_state(state).form == ui::LargeFilterData::Form::Notch) return {.name = "NOTCH"};
    if (std::strncmp(state, "Choose_tuner", 12) == 0) return tuner(std::strcmp(state, "Choose_tuner_out") != 0);
    return {};
}

bool strip_open(const char *state) { return strip_state(state).name[0] != 0; }

// Of the received sound. The picture itself is not drawn on the PC
ui::SoundStripData sound_strip_state(const char *state) {
    constexpr int kUp = static_cast<int>(ui::SoundKey::GainUp);
    if (std::strcmp(state, "Choose_waterfall") == 0) return {.open = true};
    // Each value at an end or on, so that a key at each end is dim
    if (std::strcmp(state, "Choose_waterfall_changed") == 0) {
        return {.open = true, .gain_db = -12, .contrast = 10, .averaging = ui::SoundAveraging::Medium,
                .flatten = ui::SoundFlatten::On, .speed = ui::SoundSpeed::Slow};
    }
    if (std::strcmp(state, "Choose_waterfall_marked") == 0) return {.open = true, .gain_db = 6, .marked = kUp};
    return {};
}
