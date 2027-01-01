#include "settings/section_display.h"

#include <cstdio>

namespace ui {
namespace {

constexpr const char *kOffOn[] = {"OFF", "ON"};
constexpr const char *kTimes[] = {"5 min", "10 min", "15 min", "30 min", "Never"};
// The options stand in the order of the choices
constexpr const char *kSecondVfo[] = {"SPLIT ONLY", "ALWAYS"};
constexpr const char *kFilter[] = {"OUTLINE", "SOLID"};
constexpr const char *kAntennaKey[] = {"OFF", "ON"};
constexpr const char *kKeyNames[] = {"OFF", "PRESS", "PRESS + HOLD", "TOUCH KEY"};
constexpr const char *kMeters[] = {"1 LARGE", "3 SMALL"};
constexpr const char *kBesideFilter[] = {"SIGNAL", "LAST TX"};

constexpr const char *kSecondVfoNotes[] = {"Only while SPLIT is on", "Also with SPLIT off"};
constexpr const char *kAntennaKeyNotes[] = {"ANT only shows the antenna", "Tap ANT to choose"};
constexpr const char *kKeyNamesNotes[] = {"No names above F1-F6", "Macros above F1-F6",
                                          "Two lines: press, hold", "F-KEYS key at the top"};
constexpr const char *kMetersNotes[] = {"ALC and SWR only on transmit", "ALC and SWR always in view"};
constexpr const char *kBesideFilterNotes[] = {"S meter of the last minute", "Power and SWR you last sent"};

void format_percent(int value, char *out, size_t size) { std::snprintf(out, size, "%d %%", value); }

// The setting is the time of one step, the text the time of all 30 from full scale to zero
void format_fall_time(int ms, char *out, size_t size) {
    std::snprintf(out, size, "%d.%d s", ms * 3 / 100, ms * 3 / 10 % 10);
}

// In the order of DisplayRow
constexpr RowSpec kRows[kDisplayRows] = {
    {.label = "Brightness", .type = RowType::Slide, .range = {5, 100, 1}, .format = format_percent},
    {.label = "Screen off after", .note = "Without touch, keys or knobs", .type = RowType::List, .options = kTimes},
    {.label = "Wake on transmit", .note = "Also starts the time above again", .options = kOffOn, .first_is_off = true},
    {.label = "VFO B", .options = kSecondVfo},
    {.label = "Filter style", .options = kFilter},
    {.label = "ANT button", .options = kAntennaKey, .first_is_off = true},
    {.label = "F-key labels", .options = kKeyNames, .first_is_off = true},
    {.label = "Meter layout", .options = kMeters},
    {.label = "Beside the filter", .options = kBesideFilter},
    {.label = "S-meter smoothing", .note = "Rises fast, falls slowly", .options = kOffOn, .first_is_off = true},
    {.label = "Peak hold", .note = "A mark at the highest S or power", .options = kOffOn, .first_is_off = true},
    {.label = "PEP peak", .note = "Peak mark on transmit, not the bar", .options = kOffOn, .first_is_off = true},
    {.label = "Peak decay", .note = "From full scale to zero", .type = RowType::Slide, .range = {10, 1000, 10},
     .format = format_fall_time},
};

template <typename Choice, size_t kCount>
RowValue with_note(Choice choice, const char *const (&notes)[kCount]) {
    const int value = static_cast<int>(choice);
    return {.value = value, .note = notes[value]};
}

RowValue beside_filter_row(const DisplayValues &values) {
    RowValue row = with_note(values.beside_filter, kBesideFilterNotes);
    const char *no_room = values.meters_at_top != MetersAtTop::OneLarge ? "Needs Meter layout 1 LARGE"
                          : values.frequency_at_top                    ? "Not with Waterfall LARGE"
                                                                       : nullptr;
    if (no_room != nullptr) {
        row.note = no_room;
        row.dead = true;
    }
    return row;
}

}  // namespace

PageSpec display_page() { return {kRows, {"SCREEN", "METERS"}, static_cast<size_t>(DisplayRow::MetersAtTop)}; }

std::array<RowValue, kDisplayRows> display_rows(const DisplayValues &values) {
    const bool never = values.screen_off == ScreenOff::Never;
    const char *missing = values.peak_hold ? nullptr : "Needs Peak hold";
    return {{
        {.value = values.brightness},
        {.value = static_cast<int>(values.screen_off), .note = never ? "The screen stays on" : nullptr},
        {.value = values.wake_on_transmit, .note = never ? "Not used while the screen stays on" : nullptr, .dead = never},
        with_note(values.second_vfo_shown, kSecondVfoNotes),
        {.value = values.solid_filter},
        with_note(values.antenna_touch, kAntennaKeyNotes),
        with_note(values.key_names_shown, kKeyNamesNotes),
        with_note(values.meters_at_top, kMetersNotes),
        beside_filter_row(values),
        {.value = values.smoothing},
        {.value = values.peak_hold},
        {.value = values.pep, .note = missing, .dead = !values.peak_hold},
        {.value = values.peak_fall_ms, .note = missing, .dead = !values.peak_hold},
    }};
}

}  // namespace ui
