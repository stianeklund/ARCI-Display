#include "settings_sections.h"

#include <cstdio>

namespace ui {
namespace {

constexpr const char *kOffOn[] = {"OFF", "ON"};

void format_number(int value, char *out, size_t size) { std::snprintf(out, size, "%d", value); }

void format_or_off(int value, char *out, size_t size) {
    if (value == 0) std::snprintf(out, size, "Off");
    else format_number(value, out, size);
}

void format_hz(int value, char *out, size_t size) { std::snprintf(out, size, "%d Hz", value); }

// 30 steps from full scale to zero
void format_fall_time(int ms, char *out, size_t size) { std::snprintf(out, size, "%d.%d s", ms * 3 / 100, ms * 3 / 10 % 10); }

// A level that is kept in the radio
RowValue level_row(int value, const RadioAccess &radio) {
    const Reason reason = why_locked(radio);
    return {.value = value,
            .reason = reason == Reason::None && !radio.power ? Reason::RadioOff : reason,
            .dead = !radio.link || !radio.power};
}

constexpr const char *kFilter[] = {"OUTLINE", "FILLED"};
constexpr const char *kAntenna[] = {"SHOW ONLY", "TOUCH KEY"};
constexpr const char *kMeters[] = {"ONE LARGE", "THREE"};
constexpr const char *kKeyNames[] = {"OFF", "PRESS", "PRESS + HOLD"};
constexpr const char *kLargeFilter[] = {"OFF", "TAP", "KNOB OR TAP"};
constexpr const char *kFunctions[] = {"SHOW ONLY", "TOUCH KEYS"};

constexpr RowSpec kMainScreen[] = {
    {.label = "Filter", .options = kFilter},
    {.label = "Antenna", .options = kAntenna, .first_is_off = true},
    {.label = "Meters at the top", .options = kMeters},
    {.label = "F-key names", .options = kKeyNames, .first_is_off = true},
    {.label = "Large filter graph", .options = kLargeFilter, .first_is_off = true},
    {.label = "Functions", .options = kFunctions, .first_is_off = true},
};
constexpr const char *kMetersNotes[] = {"ALC and SWR only on transmit", "ALC and SWR always in view"};
constexpr const char *kKeyNamesNotes[] = {"Macro names above F1 to F6", "Macro names above F1 to F6", "SPLIT, RIT and XIT move up"};
constexpr const char *kLargeFilterNotes[] = {"Only the small filter", "Tap FILTER to open it", "SHIFT/WIDTH knob or FILTER"};
constexpr const char *kFunctionsNotes[] = {"Only AT can still be tapped", "VOX, PRE, NR, SPLIT and the others"};

constexpr RowSpec kMeterRows[] = {
    {.label = "S-meter smoothing", .note = "Rises fast, falls slowly", .options = kOffOn, .first_is_off = true},
    {.label = "Peak hold", .note = "A mark at the highest S or power", .options = kOffOn, .first_is_off = true},
    {.label = "PEP on transmit", .note = "Only for the peak mark, not the bar", .options = kOffOn, .first_is_off = true},
    {.label = "Peak fall time", .note = "From full scale to zero", .type = RowType::Slide, .range = {10, 1000, 10},
     .format = format_fall_time},
};

constexpr RowSpec kCwRows[] = {
    {.label = "Sidetone volume", .note = "Menu 06: how loud you hear your keying", .type = RowType::Step,
     .range = {0, 20, 1}, .format = format_or_off},
    {.label = "CW pitch", .note = "Menu 40: also the tone of your keying", .type = RowType::Step,
     .range = {300, 1000, 50}, .format = format_hz},
    {.label = "Filter follows VFO in split", .note = "CW split only: A on VFO A, B on VFO B", .options = kOffOn,
     .first_is_off = true},
};

constexpr RowSpec kAudioRows[] = {
    {.label = "USB input", .note = "Menu 71: transmit audio from the PC", .type = RowType::Step, .range = {0, 9, 1},
     .format = format_number},
    {.label = "USB output", .note = "Menu 72: received audio to the PC", .type = RowType::Step, .range = {0, 9, 1},
     .format = format_number},
    {.label = "ACC2 input", .note = "Menu 73: transmit audio from ACC2", .type = RowType::Step, .range = {0, 9, 1},
     .format = format_number},
    {.label = "ACC2 output", .note = "Menu 74: received audio to ACC2", .type = RowType::Step, .range = {0, 9, 1},
     .format = format_number},
    {.label = "FM mic gain", .note = "Menu 53", .type = RowType::Step, .range = {1, 3, 1}, .format = format_number},
};

constexpr const char *kAutoInformation[] = {"OFF", "AI2", "AI4"};
constexpr const char *kTransverter[] = {"OFF", "DISPLAY", "DISPLAY + PC"};
constexpr RowSpec kCatRows[] = {
    {.label = "Radio link", .note = "Through ARCI", .type = RowType::Info},
    {.label = "Auto information (AI)", .options = kAutoInformation, .first_is_off = true},
    {.label = "CAT polling", .note = "Only needed if values stop updating", .options = kOffOn, .first_is_off = true},
    {.label = "Updates from ARCI", .options = kOffOn, .first_is_off = true},
    {.label = "Transverter frequency", .options = kTransverter, .first_is_off = true},
};
constexpr const char *kTransverterNotes[] = {"Shows the radio frequency", "Offset added by this display",
                                             "By ARCI, needs XVTR on"};

constexpr RowSpec kAntennaSwitch = {.label = "Use antenna switch", .options = kOffOn, .first_is_off = true};

}  // namespace

Reason why_locked(const RadioAccess &radio) {
    return radio.locked ? Reason::Locked : radio.link ? Reason::None : Reason::LinkLost;
}

Reason why_no_change(const RadioAccess &radio) {
    const Reason locked = why_locked(radio);
    return locked == Reason::None && radio.transmitting ? Reason::OnAir : locked;
}

std::span<const RowSpec> main_screen_specs() { return kMainScreen; }

std::array<RowValue, 6> main_screen_rows(const MainScreenValues &values) {
    return {{
        {.value = values.filter},
        {.value = values.antenna},
        {.value = values.meters, .note = kMetersNotes[values.meters]},
        {.value = values.key_names, .note = kKeyNamesNotes[values.key_names]},
        {.value = values.large_filter, .note = kLargeFilterNotes[values.large_filter]},
        {.value = values.functions, .note = kFunctionsNotes[values.functions]},
    }};
}

std::span<const RowSpec> meter_specs() { return kMeterRows; }

std::array<RowValue, 4> meter_rows(const MeterValues &values) {
    const char *missing = values.peak_hold ? nullptr : "Needs Peak hold";
    return {{
        {.value = values.smoothing},
        {.value = values.peak_hold},
        {.value = values.pep, .note = missing, .dead = !values.peak_hold},
        {.value = values.peak_fall_ms, .note = missing, .dead = !values.peak_hold},
    }};
}

std::span<const RowSpec> cw_specs() { return kCwRows; }

std::array<RowValue, 3> cw_rows(const CwValues &values) {
    return {{
        level_row(values.sidetone, values.radio),
        level_row(values.pitch, values.radio),
        {.value = values.filter_follows, .reason = why_locked(values.radio)},
    }};
}

std::span<const RowSpec> audio_specs() { return kAudioRows; }

std::array<RowValue, 5> audio_rows(const AudioValues &values) {
    std::array<RowValue, 5> rows;
    for (size_t i = 0; i < rows.size(); i++) rows[i] = level_row(values.levels[i], values.radio);
    return rows;
}

std::span<const RowSpec> cat_specs() { return kCatRows; }

std::array<RowValue, 5> cat_rows(const CatValues &values) {
    const RadioAccess &radio = values.radio;
    const char *ai_note = values.auto_information == 1   ? "Changes arrive by themselves"
                          : values.auto_information == 2 ? "As AI2, also after the radio has been off"
                          : values.polling               ? "Only CAT polling updates the main screen"
                                                         : "The main screen stands still without polling";
    return {{
        {.text = !radio.power ? "Radio off" : radio.link ? "Connected" : "Link lost", .alarm = radio.power && !radio.link},
        {.value = values.auto_information, .note = ai_note},
        {.value = values.polling},
        {.value = values.arci_updates,
         .note = values.arci_updates ? "OFF freezes the main screen" : "The main screen shows old values",
         .reason = radio.link ? Reason::None : Reason::LinkLost},
        {.value = values.transverter, .note = kTransverterNotes[values.transverter], .reason = why_no_change(radio)},
    }};
}

const RowSpec &antenna_switch_spec() { return kAntennaSwitch; }

RowValue antenna_switch_row(const AntennaSwitchValues &values) {
    return {.value = values.enabled,
            .note = !values.enabled ? "The switch itself is not turned off" : values.connected ? "Connected" : "No answer",
            .reason = why_no_change(values.radio),
            .alarm = values.enabled && !values.connected};
}

}  // namespace ui
