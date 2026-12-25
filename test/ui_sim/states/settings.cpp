#include <cstring>

#include "settings/layout.h"
#include "settings/section_display.h"
#include "settings/setting_rows.h"
#include "settings/settings_frame.h"
#include "settings_sections.h"
#include "states.h"

using namespace ui;

namespace {

SettingsFrame frame;
SettingRows rows;

void no_action(void *) {}

void show_section(lv_obj_t *screen, Section section, std::span<const RowSpec> specs, std::span<const RowValue> values) {
    frame.show_section(section);
    frame.show_message(message_for(values));
    rows.open(screen, specs, {});
    rows.show(values);
}

// The antennas are built later. This is the page as in the picture: eight keys, a line and one row
void show_antennas(lv_obj_t *screen, const RadioAccess &radio) {
    using namespace settings_layout;
    static constexpr struct { const char *name; bool fits; } kAntennas[] = {
        {"Triband", true}, {"Inverted V", false}, {"Fan Dipole", true}, {"Vertical", true},
        {"DXC", false},    {"Inverted L", false}, {"Relay 7", false},   {"Relay 8", false}};
    static Key keys[8];
    static SettingRow row;
    const float width = (kContentWidth - 8) / 2;
    for (int i = 0; i < 8; i++) {
        keys[i].create(screen, {kContentX + (i % 2) * (width + 8), kHeaderHeight + (i / 2) * 82.0f, width, 74});
        keys[i].set_text(kAntennas[i].name);
        keys[i].set_action(Trigger::Press, {no_action});
        keys[i].set_look(i == 0 ? KeyLook::Selected : KeyLook::Dim, kAntennas[i].fits);
    }
    create_panel(screen, {kContentX, 392, kContentWidth, kLineHeight}, color::kLine);
    const RowValue value = antenna_switch_row({.radio = radio});
    row.create(screen, 396, 80, antenna_switch_spec(), 0, {});
    row.show(value);
    frame.show_section(Section::Antennas);
    frame.show_message(message_for({&value, 1}));
}

}  // namespace

void show_settings(lv_obj_t *screen, const char *state) {
    const auto is = [state](const char *name) { return std::strcmp(state, name) == 0; };
    const RadioAccess on_air = {.transmitting = true}, no_link = {.link = false};
    frame.create(screen, {}, {no_action});
    if (is("Settings_display")) show_section(screen, Section::Display, display_specs(), display_rows({.brightness = 78}));
    if (is("Settings_main_screen")) show_section(screen, Section::MainScreen, main_screen_specs(), main_screen_rows({}));
    if (is("Settings_meters")) show_section(screen, Section::Meters, meter_specs(), meter_rows({}));
    if (is("Settings_CW")) show_section(screen, Section::Cw, cw_specs(), cw_rows({}));
    if (is("Settings_audio_levels")) show_section(screen, Section::Audio, audio_specs(), audio_rows({}));
    if (is("Settings_CAT_and_transverter")) show_section(screen, Section::Cat, cat_specs(), cat_rows({}));
    if (is("Settings_without_link")) {
        frame.show_mark(StateMark::LinkLost);
        show_section(screen, Section::Audio, audio_specs(), audio_rows({.radio = no_link}));
    }
    if (is("Settings_on_transmit_CW")) {
        frame.show_mark(StateMark::Transmit);
        show_section(screen, Section::Cw, cw_specs(), cw_rows({.radio = on_air}));
    }
    if (is("Settings_on_transmit")) {
        frame.show_mark(StateMark::Transmit);
        show_antennas(screen, on_air);
    }
}
