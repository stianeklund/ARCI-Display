#include "settings/section_display.h"

#include <cstdio>

namespace ui {
namespace {

constexpr const char *kOffOn[] = {"OFF", "ON"};
constexpr const char *kTimes[] = {"5 min", "10 min", "15 min", "30 min", "Never"};
constexpr const char *kRestart[] = {"RESTART"};

void format_percent(int value, char *out, size_t size) { std::snprintf(out, size, "%d %%", value); }

// In the order of DisplayRow
constexpr RowSpec kRows[] = {
    {.label = "Brightness", .type = RowType::Slide, .range = {5, 100, 1}, .format = format_percent},
    {.label = "Screen off after", .note = "Without touch, keys or knobs", .type = RowType::List, .options = kTimes},
    {.label = "Wake on transmit", .note = "Also starts the time above again", .options = kOffOn, .first_is_off = true},
    {.label = "Restart display", .note = "ARCI and the radio keep running", .type = RowType::Button, .options = kRestart},
};

}  // namespace

PageSpec display_page() { return {kRows, {"BACKLIGHT", "SYSTEM"}, 3}; }

std::array<RowValue, 4> display_rows(const DisplayValues &values) {
    const bool never = values.screen_off == ScreenOff::Never;
    return {{
        {.value = values.brightness},
        {.value = static_cast<int>(values.screen_off), .note = never ? "The screen stays on" : nullptr},
        {.value = values.wake_on_transmit, .note = never ? "Not used while the screen stays on" : nullptr, .dead = never},
        {.reason = values.on_air ? Reason::OnAir : Reason::None},
    }};
}

}  // namespace ui
