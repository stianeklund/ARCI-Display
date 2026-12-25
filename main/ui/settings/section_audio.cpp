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
    level("USB input", "Menu 71: transmit audio from the PC", 0, 9),
    level("USB output", "Menu 72: received audio to the PC", 0, 9),
    level("ACC2 input", "Menu 73: transmit audio from ACC2", 0, 9),
    level("ACC2 output", "Menu 74: received audio to ACC2", 0, 9),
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
