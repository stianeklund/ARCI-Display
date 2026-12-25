#include "settings/section_main_screen.h"

namespace ui {
namespace {

constexpr const char *kFilter[] = {"OUTLINE", "FILLED"};
constexpr const char *kMeters[] = {"ONE LARGE", "THREE"};  // In the order of MetersAtTop

// In the order of MainScreenRow
constexpr RowSpec kRows[] = {
    {.label = "Filter", .options = kFilter},
    {.label = "Meters at the top", .options = kMeters},
};

}  // namespace

std::span<const RowSpec> main_screen_specs() { return kRows; }

std::array<RowValue, 2> main_screen_rows(const MainScreenValues &values) {
    const bool one_large = values.meters_at_top == MetersAtTop::OneLarge;
    return {{
        {.value = values.filled_filter},
        {.value = static_cast<int>(values.meters_at_top),
         .note = one_large ? "ALC and SWR only on transmit" : "ALC and SWR always in view"},
    }};
}

}  // namespace ui
