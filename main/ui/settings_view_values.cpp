#include "settings_view_values.h"

#include <algorithm>
#include <cmath>
#include <iterator>

#include "antenna_control.h"
#include "cat_polling.h"
#include "gfx/lcd_init.h"
#include "macro_library.h"
#include "link_fault.h"
#include "radio/radio_subjects.h"
#include "radio_model.h"
#include "radio_settings.h"
#include "remote/remote_view.h"
#include "remote_built.h"
#include "settings/section_audio.h"
#include "settings/section_cat.h"
#include "settings/section_cw.h"
#include "settings/section_display.h"
#include "settings/section_remote_levels.h"
#include "settings/section_waterfall.h"
#include "settings_boot.h"
#include "settings_view_changes.h"
#include "websocket_client.h"

namespace {
using radio::RadioSetting;
using ui::RowValue;

static_assert(ui::kMacrosMax == radio::kMacroCount && ui::kMacroPlaces == radio::kKeyPlaceCount);
static_assert(ui::kMacroNameMax == radio::kMacroNameMax && ui::kMacroTextsMax == radio::kMacroTextsMax);
static_assert(ui::kMacroTypedMax + 1 == sizeof(radio::EditText));
static_assert(ui::kSwitchAntennas == MAX_ANTENNA_RELAYS);
static_assert(ui::kNotKnown == -1);  // As RadioSettings::value()

int value_of(RadioSetting setting) { return radio_settings().value(setting); }

ui::WaterfallValues waterfall_values() {
    const user_settings_t &settings = settings_in_use();
    return {.waterfall = settings.waterfall,
            .deck_size = settings.deck_size,
            .sound_colors = settings.sound_colors,
            .sound_speed = settings.sound_speed,
            .tx_wave = settings.tx_wave_enabled,
            .listen_view = settings.listen_view,
            .sound_gain_db = settings.sound_gain_db,
            .sound_contrast = settings.sound_contrast,
            .sound_averaging = settings.sound_averaging,
            .sound_flatten = settings.sound_flatten,
            .sound_cleaning = settings.sound_cleaning};
}

ui::DisplayValues display_values() {
    // The console can change the backlight without saving it. 0 is a dark screen, not a brightness
    const uint8_t now = lcd_get_backlight_level();
    const auto time = std::ranges::find(kScreenOffTimes, settings_in_use().screensaver_timeout);
    return {.brightness = brightness_percent(now > 0 ? now : settings_in_use().brightness),
            .screen_off = static_cast<ui::ScreenOff>(time - std::begin(kScreenOffTimes)),
            .wake_on_transmit = settings_in_use().wake_on_tx_enabled,
            .second_vfo_shown = settings_in_use().second_vfo_shown,
            .solid_filter = settings_in_use().solid_filter_graph_enabled,
            .antenna_touch = settings_in_use().antenna_touch,
            .key_names_shown = settings_in_use().key_names_shown,
            .meters_at_top = settings_in_use().meters_at_top,
            .beside_filter = settings_in_use().beside_filter,
            .frequency_at_top = kRemoteBuilt && settings_in_use().waterfall == ui::Waterfall::Large,
            .smoothing = settings_in_use().smeter_averaging_enabled,
            .peak_hold = settings_in_use().peak_hold_enabled,
            .pep = settings_in_use().pep_enabled,
            .peak_fall_ms = static_cast<int>(settings_in_use().peak_hold_duration_ms)};
}

ui::AntennasValues antennas_values() {
    const auto &state =
        *static_cast<const antenna_system_state_t *>(lv_subject_get_pointer(&radio_antenna_state_subject));
    ui::AntennasValues values = {.use_switch = settings_in_use().antenna_switch_enabled,
                                 .switch_answers = websocket_client_is_connected(),
                                 .switch_antenna = state.active_antenna,
                                 .radio_antenna = value_of(RadioSetting::AntennaConnector),
                                 .radio = radio_access()};
    for (int i = 0; i < ui::kSwitchAntennas; i++) {
        values.names[i] = state.antennas[i].name;
        values.available[i] = state.reported && state.antennas[i].available;
    }
    return values;
}

ui::CwValues cw_values() {
    return {.sidetone = value_of(RadioSetting::Sidetone),
            .pitch_hz = value_of(RadioSetting::CwPitch),
            .filter_follows = value_of(RadioSetting::FilterFollowsVfo) > 0,
            .speed_wpm = value_of(RadioSetting::KeyingSpeed),
            .radio = radio_access()};
}

ui::AudioValues audio_values() {
    return {.usb_input = value_of(RadioSetting::UsbInput),
            .usb_output = value_of(RadioSetting::UsbOutput),
            .acc2_input = value_of(RadioSetting::Acc2Input),
            .acc2_output = value_of(RadioSetting::Acc2Output),
            .fm_mic_gain = value_of(RadioSetting::FmMicGain),
            .radio = radio_access(),
            .listen_speaker = settings_in_use().listen_speaker,
            .listen_usb = settings_in_use().listen_usb};
}

std::optional<ui::AutoInformation> auto_information() {
    switch (cat_polling_get_ai_mode()) {
        case AI_MODE_UNKNOWN: break;
        case AI_MODE_OFF: return ui::AutoInformation::Off;
        case AI_MODE_ON: return ui::AutoInformation::On;
        case AI_MODE_ON_BACKUP: return ui::AutoInformation::OnWithBackup;
    }
    return std::nullopt;
}

std::optional<bool> arci_updates() {
    const int on = value_of(RadioSetting::UpdatesFromArci);
    return on < 0 ? std::nullopt : std::optional(on != 0);
}

std::optional<ui::TransverterOffset> transverter() {
    const int by_arci = value_of(RadioSetting::TransverterByArci);
    if (by_arci < 0) return std::nullopt;
    if (by_arci > 0) return ui::TransverterOffset::AddedByArci;
    return settings_in_use().xvtr_offset_mix_enabled ? ui::TransverterOffset::AddedByDisplay
                                                     : ui::TransverterOffset::Off;
}

ui::CatValues cat_values() {
    return {.auto_information = auto_information(),
            .polling = settings_in_use().cat_polling_enabled,
            .arci_updates = arci_updates(),
            .transverter = transverter(),
            .radio = radio_access()};
}

ui::MacrosData macros_data() {
    const radio::MacroStore &store = macro_library_store();
    ui::MacrosData data;
    for (int id = 1; id <= radio::kMacroCount; id++) {
        const radio::Macro *macro = store.find(static_cast<uint8_t>(id));
        if (macro == nullptr) continue;
        data.macros[data.count++] = {macro->id, static_cast<uint8_t>(store.place_of(macro->id)), macro->name,
                                     macro->command};
    }
    for (int place = 1; place <= ui::kMacroPlaces; place++) {
        const radio::Macro *macro = store.on_place(place);
        data.places[place - 1] = macro != nullptr ? macro->id : 0;
    }
    data.free_id = store.free_id();
    data.link = radio_access().link;
    data.asking = macro_library_answers() == MacroAnswers::Waiting;
    return data;
}
}  // namespace

ui::RadioAccess radio_access() {
    using Link = radio::LinkMonitor::State;
    const Link link = radio_model().link();
    const radio::TxTracker &transmit = radio_model().transmit();
    return {.locked = lv_subject_get_int(&radio_lock_subject) > 0,
            .link = link == Link::Connected || link == Link::RadioOff,
            .power = link != Link::RadioOff,
            .transmitting = transmit.transmitting() || transmit.tuner_active(),
            .transmit_known = radio_model().transmit_known(),
            .remote_lost = link_fault() == LinkFault::RemoteLost};
}

ui::StateMark state_mark() {
    const ui::RadioAccess radio = radio_access();
    if (!radio.link || radio.remote_lost) return ui::StateMark::LinkLost;
    return radio.power && radio.transmitting ? ui::StateMark::Transmit : ui::StateMark::None;
}

void show_section(ui::SettingsScreen &screen, ui::Section section) {
    using ui::Section;
    switch (section) {
        case Section::Waterfall: screen.show(waterfall_rows(waterfall_values(), kRemoteBuilt)); break;
        case Section::Display: screen.show(display_rows(display_values())); break;
        case Section::Antennas: screen.show(antennas_values()); break;
        case Section::Cw:
            if constexpr (kRemoteBuilt) screen.show(cw_client_rows(cw_values(), remote_now()));
            else screen.show(cw_rows(cw_values()));
            break;
        case Section::Audio:
            if constexpr (kRemoteBuilt) screen.show(audio_client_rows(audio_values(), remote_now()));
            else screen.show(audio_rows(audio_values()));
            break;
        case Section::Macros: screen.show(macros_data()); break;
        case Section::Cat: screen.show(cat_rows(cat_values())); break;
        case Section::Remote:
            if constexpr (kRemoteBuilt) screen.show(remote_rows(remote_now()));
            break;
    }
}
