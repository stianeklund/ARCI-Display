#include "settings/section_audio.h"

#include <cstdio>

namespace ui {
namespace {

void format_level(int value, char *out, size_t size) { std::snprintf(out, size, "%d", value); }

constexpr RowSpec level(const char *label, const char *note, int min, int max) {
    return {.label = label, .note = note, .type = RowType::Step, .range = {min, max, 1}, .format = format_level};
}

// In the order of AudioRow
constexpr RowSpec kRows[] = {
    level("USB TX audio", "Menu 71: level from the PC", 0, 9),
    level("USB RX audio", "Menu 72: level to the PC", 0, 9),
    level("ACC2 TX audio", "Menu 73: level into the radio", 0, 9),
    level("ACC2 RX audio", "Menu 74: level out of the radio", 0, 9),
    level("FM mic gain", "Menu 53", 1, 3),
};

}  // namespace

std::span<const RowSpec> audio_specs() { return kRows; }

std::array<RowValue, 5> audio_rows(const AudioValues &values) {
    return {{
        level_row(values.usb_input, values.radio),
        level_row(values.usb_output, values.radio),
        level_row(values.acc2_input, values.radio),
        level_row(values.acc2_output, values.radio),
        level_row(values.fm_mic_gain, values.radio),
    }};
}

}  // namespace ui
