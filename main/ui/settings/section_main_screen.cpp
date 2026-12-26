#include "settings/section_main_screen.h"

namespace ui {
namespace {

// The options stand in the order of the choices
constexpr const char *kSecondVfo[] = {"SPLIT ONLY", "ALWAYS"};
constexpr const char *kFilter[] = {"OUTLINE", "SOLID"};
constexpr const char *kAntennaKey[] = {"OFF", "ON"};
constexpr const char *kMeters[] = {"1 LARGE", "3 SMALL"};
constexpr const char *kKeyNames[] = {"OFF", "PRESS", "PRESS + HOLD"};

constexpr const char *kSecondVfoNotes[] = {"Only while SPLIT is on", "Also with SPLIT off"};
constexpr const char *kAntennaKeyNotes[] = {"ANT only shows the antenna", "Tap ANT to choose"};
constexpr const char *kMetersNotes[] = {"ALC and SWR only on transmit", "ALC and SWR always in view"};
constexpr const char *kKeyNamesNotes[] = {"No names above F1 to F6", "Macro names above F1 to F6",
                                          "SPLIT, RIT and XIT move up"};

// In the order of MainScreenRow
constexpr RowSpec kRows[] = {
    {.label = "VFO B", .options = kSecondVfo},
    {.label = "Filter style", .options = kFilter},
    {.label = "ANT button", .options = kAntennaKey, .first_is_off = true},
    {.label = "Meter layout", .options = kMeters},
    {.label = "F-key labels", .options = kKeyNames, .first_is_off = true},
};

template <typename Choice, size_t kCount>
RowValue with_note(Choice choice, const char *const (&notes)[kCount]) {
    const int value = static_cast<int>(choice);
    return {.value = value, .note = notes[value]};
}

}  // namespace

std::span<const RowSpec> main_screen_specs() { return kRows; }

std::array<RowValue, 5> main_screen_rows(const MainScreenValues &values) {
    return {{
        with_note(values.second_vfo_shown, kSecondVfoNotes),
        {.value = values.solid_filter},
        with_note(values.antenna_touch, kAntennaKeyNotes),
        with_note(values.meters_at_top, kMetersNotes),
        with_note(values.key_names_shown, kKeyNamesNotes),
    }};
}

}  // namespace ui
