#include "settings/section_meters.h"

#include <cstdio>

namespace ui {
namespace {

constexpr const char *kOffOn[] = {"OFF", "ON"};

// The setting is the time of one step, the text the time of all 30 from full scale to zero
void format_fall_time(int ms, char *out, size_t size) {
    std::snprintf(out, size, "%d.%d s", ms * 3 / 100, ms * 3 / 10 % 10);
}

// In the order of MetersRow
constexpr RowSpec kRows[] = {
    {.label = "S-meter smoothing", .note = "Rises fast, falls slowly", .options = kOffOn, .first_is_off = true},
    {.label = "Peak hold", .note = "A mark at the highest S or power", .options = kOffOn, .first_is_off = true},
    {.label = "PEP on transmit", .note = "Only for the peak mark, not the bar", .options = kOffOn, .first_is_off = true},
    {.label = "Peak fall time", .note = "From full scale to zero", .type = RowType::Slide, .range = {10, 1000, 10},
     .format = format_fall_time},
};

}  // namespace

std::span<const RowSpec> meters_specs() { return kRows; }

std::array<RowValue, 4> meters_rows(const MetersValues &values) {
    const char *missing = values.peak_hold ? nullptr : "Needs Peak hold";
    return {{
        {.value = values.smoothing},
        {.value = values.peak_hold},
        {.value = values.pep, .note = missing, .dead = !values.peak_hold},
        {.value = values.peak_fall_ms, .note = missing, .dead = !values.peak_hold},
    }};
}

}  // namespace ui
