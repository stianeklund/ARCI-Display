#include "settings/section_main_screen.h"

namespace ui {
namespace {

// The options stand in the order of the choices
constexpr const char *kFilter[] = {"OUTLINE", "FILLED"};
constexpr const char *kAntenna[] = {"SHOW ONLY", "TOUCH KEY"};
constexpr const char *kMeters[] = {"ONE LARGE", "THREE"};
constexpr const char *kKeyNames[] = {"OFF", "PRESS", "PRESS + HOLD"};
constexpr const char *kLargeFilter[] = {"OFF", "TAP", "KNOB OR TAP"};
constexpr const char *kFunctions[] = {"SHOW ONLY", "TOUCH KEYS"};

constexpr const char *kMetersNotes[] = {"ALC and SWR only on transmit", "ALC and SWR always in view"};
constexpr const char *kKeyNamesNotes[] = {"Macro names above F1 to F6", "Macro names above F1 to F6",
                                          "SPLIT, RIT and XIT move up"};
constexpr const char *kLargeFilterNotes[] = {"Only the small filter", "Tap FILTER to open it", "SHIFT/WIDTH knob or FILTER"};
constexpr const char *kFunctionsNotes[] = {"Only AT can still be tapped", "VOX, PRE, NR, SPLIT and the others"};

// In the order of MainScreenRow
constexpr RowSpec kRows[] = {
    {.label = "Filter", .options = kFilter},
    {.label = "Antenna", .options = kAntenna, .first_is_off = true},
    {.label = "Meters at the top", .options = kMeters},
    {.label = "F-key names", .options = kKeyNames, .first_is_off = true},
    {.label = "Large filter graph", .options = kLargeFilter, .first_is_off = true},
    {.label = "Functions", .options = kFunctions, .first_is_off = true},
};

template <typename Choice, size_t kCount>
RowValue with_note(Choice choice, const char *const (&notes)[kCount]) {
    const int value = static_cast<int>(choice);
    return {.value = value, .note = notes[value]};
}

}  // namespace

std::span<const RowSpec> main_screen_specs() { return kRows; }

std::array<RowValue, 6> main_screen_rows(const MainScreenValues &values) {
    return {{
        {.value = values.filled_filter},
        {.value = static_cast<int>(values.antenna_touch)},
        with_note(values.meters_at_top, kMetersNotes),
        with_note(values.key_names_shown, kKeyNamesNotes),
        with_note(values.large_filter_opens, kLargeFilterNotes),
        with_note(values.function_touch, kFunctionsNotes),
    }};
}

}  // namespace ui
