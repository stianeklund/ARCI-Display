#include "settings/section_cw.h"

#include <cstdio>

namespace ui {
namespace {

constexpr const char *kOffOn[] = {"OFF", "ON"};

void format_volume(int value, char *out, size_t size) {
    if (value == 0) std::snprintf(out, size, "Off");
    else std::snprintf(out, size, "%d", value);
}

void format_hz(int value, char *out, size_t size) { std::snprintf(out, size, "%d Hz", value); }

// In the order of CwRow
constexpr RowSpec kRows[] = {
    {.label = "Auto filter A/B", .note = "CW split only: A on VFO A, B on VFO B", .options = kOffOn,
     .first_is_off = true},
    {.label = "Sidetone volume", .note = "Menu 06: the radio's sidetone volume", .type = RowType::Step,
     .range = {0, 20, 1}, .format = format_volume},
    {.label = "CW pitch", .note = "Menu 40: the radio's sidetone pitch", .type = RowType::Step,
     .range = {300, 1000, 50}, .format = format_hz},
};

}  // namespace

PageSpec cw_page() { return {kRows, {"KEYING & SPLIT", "SIDETONE"}, 1}; }

std::array<RowValue, 3> cw_rows(const CwValues &values) {
    return {{
        {.value = values.filter_follows, .reason = why_locked(of_arci(values.radio))},
        level_row(values.sidetone, values.radio),
        level_row(values.pitch_hz, values.radio),
    }};
}

}  // namespace ui
