#include "main_screen/strip_choices.h"

namespace ui {
namespace {

constexpr const char *kModes[] = {"LSB", "USB", "CW", "CW-R", "FSK", "FSK-R", "AM", "FM"};
constexpr const char *kAgc[] = {"SLOW", "FAST", "OFF"};
constexpr const char *kNoiseReduction[] = {"OFF", "NR1", "NR2"};
constexpr const char *kNoiseBlanker[] = {"OFF", "NB1", "NB2", "NB3"};
constexpr const char *kBands[] = {"160", "80", "60", "40", "30", "20", "17", "15", "12", "10", "6"};
constexpr const char *kConnectors[] = {"ANT 1", "ANT 2"};
constexpr const char *kFKeyNames[kFKeys] = {"F1", "F2", "F3", "F4", "F5", "F6"};
constexpr const char *kFrequencyKeys[] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "0", ".", "DEL", "SET"};

StripData strip(const char *name, std::span<const char *const> labels, int chosen) {
    StripData data = {.name = name};
    for (size_t i = 0; i < labels.size() && i < data.options.size(); i++) {
        data.options[i] = {.label = labels[i], .chosen = static_cast<int>(i) == chosen};
    }
    return data;
}

}  // namespace

StripData mode_strip(int chosen, std::optional<bool> data) {
    StripData result = strip("MODE", kModes, chosen);
    if (data) result.extra = {.label = "DATA", .chosen = *data};
    return result;
}

StripData agc_strip(int chosen) { return strip("AGC", kAgc, chosen); }
StripData noise_reduction_strip(int chosen) { return strip("NR", kNoiseReduction, chosen); }
StripData noise_blanker_strip(int chosen) { return strip("NB", kNoiseBlanker, chosen); }

StripData filter_strip(int chosen) {
    return {.name = "FILTER", .options = {{{.label = "A", .note = "wide", .chosen = chosen == 0}, {.label = "B", .note = "narrow", .chosen = chosen == 1}}}};
}

StripData connector_strip(int chosen) { return strip("ANTENNA", kConnectors, chosen); }

StripData antenna_strip(std::span<const char *const> names, int chosen, bool answers) {
    return strip(answers ? "ANTENNA" : "NO LINK", names, chosen);
}

StripData f_keys_strip(std::span<const FKeyMacro, kFKeys> macros, bool answers) {
    StripData data = {.name = answers ? "F-KEYS" : "NO ANSWER"};
    for (int i = 0; i < kFKeys; i++) {
        const auto &[name, transmits] = macros[i];
        data.options[i] = {.label = name != nullptr ? name : "\u2014", .transmits = transmits, .f_key = kFKeyNames[i]};
    }
    return data;
}

StripData band_strip(int chosen) {
    StripData result = strip("BAND", kBands, chosen);
    result.extra = {.label = "TYPE"};
    return result;
}

StripData frequency_strip() {
    StripData result = strip("FREQ", kFrequencyKeys, kSetKey);
    result.options[kSetKey].wide = true;
    return result;
}

char typed_character(int option) { return option >= 0 && option < kDeleteKey ? kFrequencyKeys[option][0] : '\0'; }

}  // namespace ui
