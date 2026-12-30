#include <cstring>

#include "settings/section_antennas.h"
#include "settings/section_audio.h"
#include "settings/section_cat.h"
#include "settings/section_cw.h"
#include "settings/section_display.h"
#include "settings/section_main_screen.h"
#include "settings/setting_columns.h"
#include "settings/settings_frame.h"
#include "states.h"

using namespace ui;

namespace {

SettingsFrame frame;
SettingColumns columns;
AntennasPage antennas;

constexpr RadioAccess kOnAir = {.transmitting = true}, kNoLink = {.link = false}, kLocked = {.locked = true},
                      kRadioOff = {.power = false};

void show_page(lv_obj_t *screen, Section section, const PageSpec &page, std::span<const RowValue> values, int chosen) {
    frame.show_section(section);
    frame.show_message(message_for(values));
    columns.open(screen, page, chosen, {}, {[](void *, int) {}});
    columns.show(values);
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
    const auto main_screen = [&](const MainScreenValues &values, int chosen = 0) {
        static MainScreenRows rows;  // The page points into it
        rows = main_screen_rows(values, false);
        show_page(screen, Section::MainScreen, main_screen_page(false), rows, chosen);
    };
    const auto cw = [&](const CwValues &values, int chosen = 0) {
        show_page(screen, Section::Cw, cw_page(), cw_rows(values), chosen);
    };
    const auto audio = [&](const AudioValues &values, int chosen = 0) {
        show_page(screen, Section::Audio, audio_page(), audio_rows(values), chosen);
    };
    const auto cat = [&](const CatValues &values, int chosen = 0) {
        show_page(screen, Section::Cat, cat_page(), cat_rows(values), chosen);
    };
    const auto brightness = [&](int chosen) {
        show_page(screen, Section::Display, display_page(), display_rows({.brightness = 78}), chosen);
    };

    frame.create(screen, {}, {[](void *) {}});
    if (is("Settings_display")) brightness(0);
    if (is("Settings_display_restart")) brightness(static_cast<int>(DisplayRow::Restart));

    if (is("Settings_main_screen")) main_screen({});
    if (is("Settings_main_screen_other_choices")) {
        main_screen({.second_vfo_shown = SecondVfoShown::Always,
                     .antenna_touch = AntennaTouch::TouchKey,
                     .meters_at_top = MetersAtTop::OneLarge,
                     .key_names_shown = KeyNamesShown::PressAndHold},
                    static_cast<int>(MainScreenRow::KeyNames));
    }
    if (is("Settings_main_screen_no_key_names")) {
        main_screen({.solid_filter = false,
                     .antenna_touch = AntennaTouch::ShowOnly,
                     .meters_at_top = MetersAtTop::OneLarge,
                     .key_names_shown = KeyNamesShown::Off});
    }
    if (is("Settings_main_screen_touch_key")) {
        main_screen({.meters_at_top = MetersAtTop::OneLarge, .key_names_shown = KeyNamesShown::TouchKey},
                    static_cast<int>(MainScreenRow::KeyNames));
    }

    // Without the two rows of the client
    constexpr int kPeakFallTime = static_cast<int>(MainScreenRow::PeakFallTime) - static_cast<int>(kClientRows);
    if (is("Settings_main_screen_peak_decay_off")) main_screen({}, kPeakFallTime);
    if (is("Settings_main_screen_peak_hold")) {
        main_screen({.smoothing = false, .peak_hold = true, .peak_fall_ms = 500}, kPeakFallTime);
    }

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
    if (is("Settings_CW_knob")) {
        cw(cw_values({}), static_cast<int>(CwRow::Pitch));
        columns.mark(true);
        frame.show_knob(Section::Cw, false);
    }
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
        cat({.auto_information = AutoInformation::On, .arci_updates = true, .transverter = TransverterOffset::Off});
    }
    if (is("Settings_CAT_all_changed")) {
        cat({.auto_information = AutoInformation::Off,
             .polling = true,
             .arci_updates = false,
             .transverter = TransverterOffset::AddedByArci});
    }
    if (is("Settings_CAT_without_link")) {
        frame.show_mark(StateMark::LinkLost);
        cat({.auto_information = AutoInformation::OnWithBackup,
             .arci_updates = true,
             .transverter = TransverterOffset::AddedByDisplay,
             .radio = kNoLink});
    }
    if (is("Settings_CAT_not_known")) cat({});  // Not in the design
    if (is("Settings_CAT_transverter")) {
        cat({.auto_information = AutoInformation::On, .arci_updates = true, .transverter = TransverterOffset::Off},
            static_cast<int>(CatRow::Transverter));
    }
}
