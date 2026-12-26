#include <cstring>

#include "settings/section_antennas.h"
#include "settings/section_audio.h"
#include "settings/section_cat.h"
#include "settings/section_cw.h"
#include "settings/section_display.h"
#include "settings/section_main_screen.h"
#include "settings/section_meters.h"
#include "settings/setting_rows.h"
#include "settings/settings_frame.h"
#include "states.h"

using namespace ui;

namespace {

SettingsFrame frame;
SettingRows rows;
AntennasPage antennas;

constexpr RadioAccess kOnAir = {.transmitting = true}, kNoLink = {.link = false}, kLocked = {.locked = true},
                      kRadioOff = {.power = false};

void show_section(lv_obj_t *screen, Section section, std::span<const RowSpec> specs, std::span<const RowValue> values) {
    frame.show_section(section);
    frame.show_message(message_for(values));
    rows.open(screen, specs, {});
    rows.show(values);
}

void show_antennas(lv_obj_t *screen, const AntennasValues &values) {
    antennas.create(screen, {});
    antennas.show(values);
    frame.show_section(Section::Antennas);
    frame.show_message(antennas_message(values));
}

AntennasValues antennas_of_switch(const RadioAccess &radio) {
    return {.use_switch = true,
            .switch_answers = true,
            .switch_antenna = 1,
            .names = {"Triband", "Inverted V", "Fan Dipole", "Vertical", "DXC", "Inverted L", "Relay 7", "Relay 8"},
            .available = {true, false, true, true},
            .radio = radio};
}

CwValues cw_values(const RadioAccess &radio) {
    return {.sidetone = 5, .pitch_hz = 700, .filter_follows = true, .radio = radio};
}

AudioValues audio_values(const RadioAccess &radio) {
    return {.usb_input = 5, .usb_output = 5, .acc2_input = 5, .acc2_output = 5, .fm_mic_gain = 2, .radio = radio};
}

}  // namespace

void show_settings(lv_obj_t *screen, const char *state) {
    const auto is = [state](const char *name) { return std::strcmp(state, name) == 0; };
    const auto main_screen = [&](const MainScreenValues &values) {
        show_section(screen, Section::MainScreen, main_screen_specs(), main_screen_rows(values));
    };
    const auto meters = [&](const MetersValues &values) {
        show_section(screen, Section::Meters, meters_specs(), meters_rows(values));
    };
    const auto cw = [&](const CwValues &values) { show_section(screen, Section::Cw, cw_specs(), cw_rows(values)); };
    const auto audio = [&](const AudioValues &values) {
        show_section(screen, Section::Audio, audio_specs(), audio_rows(values));
    };
    const auto cat = [&](const CatValues &values) { show_section(screen, Section::Cat, cat_specs(), cat_rows(values)); };

    frame.create(screen, {}, {[](void *) {}});
    if (is("Settings_display")) show_section(screen, Section::Display, display_specs(), display_rows({.brightness = 78}));

    if (is("Settings_main_screen")) main_screen({.filled_filter = true});
    if (is("Settings_main_screen_least_to_touch")) {
        main_screen({.filled_filter = true,
                     .antenna_touch = AntennaTouch::TouchKey,
                     .meters_at_top = MetersAtTop::OneLarge,
                     .key_names_shown = KeyNamesShown::PressAndHold,
                     .large_filter_opens = LargeFilterOpens::Never,
                     .function_touch = FunctionTouch::ShowOnly});
    }
    if (is("Settings_main_screen_no_key_names")) {
        main_screen({.antenna_touch = AntennaTouch::ShowOnly,
                     .meters_at_top = MetersAtTop::OneLarge,
                     .key_names_shown = KeyNamesShown::Off,
                     .large_filter_opens = LargeFilterOpens::ByTap});
    }

    if (is("Settings_meters")) meters({});
    if (is("Settings_meters_with_peak_hold")) meters({.smoothing = false, .peak_hold = true, .peak_fall_ms = 500});

    if (is("Settings_antennas")) show_antennas(screen, antennas_of_switch({}));
    if (is("Settings_antennas_when_locked")) show_antennas(screen, antennas_of_switch(kLocked));
    if (is("Settings_antenna_switch_without_answer")) {
        AntennasValues values = antennas_of_switch({});
        values.switch_answers = false;
        values.radio_antenna = 0;
        show_antennas(screen, values);
    }
    if (is("Settings_antenna_switch_off")) show_antennas(screen, {.radio_antenna = 0});
    if (is("Settings_antenna_switch_off_radio_off")) show_antennas(screen, {.radio_antenna = 0, .radio = kRadioOff});
    if (is("Settings_on_transmit")) {
        frame.show_mark(StateMark::Transmit);
        show_antennas(screen, antennas_of_switch(kOnAir));
    }

    if (is("Settings_CW")) cw(cw_values({}));
    if (is("Settings_CW_when_locked")) cw({.sidetone = 0, .pitch_hz = 1000, .radio = kLocked});
    if (is("Settings_on_transmit_CW")) {
        frame.show_mark(StateMark::Transmit);
        cw(cw_values(kOnAir));
    }

    if (is("Settings_audio_levels")) audio(audio_values({}));
    if (is("Settings_audio_levels_at_the_limits")) {
        audio({.usb_input = 0, .usb_output = 9, .acc2_input = 1, .acc2_output = 8, .fm_mic_gain = 3});
    }
    if (is("Settings_audio_levels_radio_off")) audio(audio_values(kRadioOff));
    if (is("Settings_audio_levels_not_known")) audio({});  // Not in the design
    if (is("Settings_without_link")) {
        frame.show_mark(StateMark::LinkLost);
        audio(audio_values(kNoLink));
    }

    if (is("Settings_CAT_and_transverter")) {
        cat({.auto_information = AutoInformation::On, .arci_updates = true, .transverter = TransverterFrequency::Off});
    }
    if (is("Settings_CAT_all_changed")) {
        cat({.auto_information = AutoInformation::Off,
             .polling = true,
             .arci_updates = false,
             .transverter = TransverterFrequency::AddedByArci});
    }
    if (is("Settings_CAT_without_link")) {
        frame.show_mark(StateMark::LinkLost);
        cat({.auto_information = AutoInformation::OnWithBackup,
             .arci_updates = true,
             .transverter = TransverterFrequency::AddedByDisplay,
             .radio = kNoLink});
    }
    if (is("Settings_CAT_not_known")) cat({});  // Not in the design
}
