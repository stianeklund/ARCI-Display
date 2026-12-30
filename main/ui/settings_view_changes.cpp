#include "settings_view_changes.h"

#include <algorithm>
#include <optional>

#include "antenna_link.h"
#include "cat_parser.h"
#include "cat_polling.h"
#include "esp_log.h"
#include "radio/radio_subjects.h"
#include "radio_settings.h"
#include "remote/remote_client.h"
#include "remote/remote_view.h"
#include "remote_built.h"
#include "settings/section_antennas.h"
#include "settings/section_audio.h"
#include "settings/section_cat.h"
#include "settings/section_cw.h"
#include "settings/section_display.h"
#include "settings/section_remote_levels.h"
#include "settings/section_waterfall.h"
#include "settings_boot.h"
#include "settings_view_values.h"

namespace {
using radio::RadioSetting;
using ui::Reason;

constexpr char kTag[] = "SETTINGS_VIEW";
constexpr int kLowestPercent = 5;
constexpr int kFullLevel = 255;

constexpr uint8_t brightness_level(int percent) {
    return static_cast<uint8_t>((percent * kFullLevel + 50) / 100);
}

Reason change(RadioSetting setting, int value) {
    switch (radio_settings().change(setting, value)) {
        case radio::Refusal::None: break;
        case radio::Refusal::Locked: return Reason::Locked;
        case radio::Refusal::NoArci: return Reason::NoArci;
        case radio::Refusal::RemoteLost: return Reason::RemoteLost;
        case radio::Refusal::OnAir: return Reason::OnAir;
        case radio::Refusal::TransmitUnknown: return Reason::TransmitUnknown;
        case radio::Refusal::RadioOff: return Reason::RadioOff;
    }
    return Reason::None;
}

void change_display(ui::DisplayRow row, int value) {
    user_settings_t &settings = settings_in_use();
    switch (row) {
        case ui::DisplayRow::Brightness:
            settings.brightness = brightness_level(value);
            screensaver_set_brightness(settings.brightness);
            break;
        case ui::DisplayRow::ScreenOff:
            settings.screensaver_timeout = kScreenOffTimes[value];
            screensaver_set_timeout(settings.screensaver_timeout);
            break;
        case ui::DisplayRow::WakeOnTransmit:
            settings.wake_on_tx_enabled = value != 0;
            screensaver_set_wake_on_tx(settings.wake_on_tx_enabled);
            break;
        case ui::DisplayRow::SecondVfo:
            settings.second_vfo_shown = static_cast<ui::SecondVfoShown>(value);
            lv_subject_set_int(&radio_second_vfo_shown_subject, value);
            break;
        case ui::DisplayRow::Filter:
            settings.solid_filter_graph_enabled = value != 0;
            lv_subject_set_int(&radio_solid_filter_graph_subject, value);
            break;
        case ui::DisplayRow::Antenna:
            settings.antenna_touch = static_cast<ui::AntennaTouch>(value);
            lv_subject_set_int(&radio_antenna_touch_subject, value);
            break;
        case ui::DisplayRow::KeyNames:
            settings.key_names_shown = static_cast<ui::KeyNamesShown>(value);
            lv_subject_set_int(&radio_key_names_shown_subject, value);
            break;
        case ui::DisplayRow::MetersAtTop:
            settings.meters_at_top = static_cast<ui::MetersAtTop>(value);
            lv_subject_set_int(&radio_meters_at_top_subject, value);
            break;
        case ui::DisplayRow::BesideFilter:
            settings.beside_filter = static_cast<ui::BesideFilter>(value);
            lv_subject_set_int(&radio_beside_filter_subject, value);
            break;
        case ui::DisplayRow::Smoothing:
            settings.smeter_averaging_enabled = value != 0;
            lv_subject_set_int(&radio_smeter_averaging_subject, value);
            break;
        case ui::DisplayRow::PeakHold:
            settings.peak_hold_enabled = value != 0;
            lv_subject_set_int(&radio_peak_hold_enabled_subject, value);
            break;
        case ui::DisplayRow::Pep:
            settings.pep_enabled = value != 0;
            lv_subject_set_int(&radio_pep_enabled_subject, value);
            break;
        case ui::DisplayRow::PeakFallTime:
            settings.peak_hold_duration_ms = static_cast<uint32_t>(value);
            lv_subject_set_int(&radio_peak_hold_duration_subject, value);
            break;
    }
    settings_in_use_save();
}

void change_waterfall(ui::WaterfallRow row, int value) {
    user_settings_t &settings = settings_in_use();
    switch (row) {
        case ui::WaterfallRow::Waterfall:
            settings.waterfall = static_cast<ui::Waterfall>(value);
            lv_subject_set_int(&radio_waterfall_subject, value);
            break;
        case ui::WaterfallRow::DeckSize:
            settings.deck_size = static_cast<ui::DeckSize>(value);
            lv_subject_set_int(&radio_deck_size_subject, value);
            break;
        case ui::WaterfallRow::SoundColors:
            settings.sound_colors = static_cast<ui::SoundColors>(value);
            lv_subject_set_int(&radio_sound_colors_subject, value);
            break;
        case ui::WaterfallRow::SoundSpeed:
            settings.sound_speed = ui::kSoundSpeeds[value];
            lv_subject_set_int(&radio_sound_speed_subject, static_cast<int>(settings.sound_speed));
            break;
        case ui::WaterfallRow::TxWave:
            settings.tx_wave_enabled = value != 0;
            lv_subject_set_int(&radio_tx_wave_subject, value);
            break;
        case ui::WaterfallRow::ListenView:  // The main screen opens the radio anew when it draws again
            settings.listen_view = static_cast<ui::ListenView>(value);
            break;
        case ui::WaterfallRow::SoundGain:
            settings.sound_gain_db = static_cast<int8_t>(value);
            lv_subject_set_int(&radio_sound_gain_subject, value);
            break;
        case ui::WaterfallRow::SoundContrast:
            settings.sound_contrast = static_cast<uint8_t>(value);
            lv_subject_set_int(&radio_sound_contrast_subject, value);
            break;
        case ui::WaterfallRow::SoundAveraging:
            settings.sound_averaging = static_cast<ui::SoundAveraging>(value);
            lv_subject_set_int(&radio_sound_averaging_subject, value);
            break;
        case ui::WaterfallRow::SoundFlatten:
            settings.sound_flatten = ui::kSoundFlattens[value];
            lv_subject_set_int(&radio_sound_flatten_subject, static_cast<int>(settings.sound_flatten));
            break;
        case ui::WaterfallRow::SoundCleaning:
            settings.sound_cleaning = static_cast<ui::SoundCleaning>(value);
            lv_subject_set_int(&radio_sound_cleaning_subject, value);
            break;
    }
    settings_in_use_save();
}

Reason change_antennas(ui::AntennasRow row, int value) {
    if (row == ui::AntennasRow::RadioAntenna) return change(RadioSetting::AntennaConnector, value);
    if (const Reason reason = why_no_change(radio_access()); reason != Reason::None) return reason;
    if (row == ui::AntennasRow::SwitchAntenna) {
        antenna_link_select(static_cast<uint8_t>(value));  // The switch tells when it is done
        return Reason::None;
    }
    settings_in_use().antenna_switch_enabled = value != 0;
    antenna_link_set_enabled(value != 0);
    settings_in_use_save();
    return Reason::None;
}

Reason change_cw(ui::CwRow row, int value) {
    switch (row) {
        case ui::CwRow::Sidetone: return change(RadioSetting::Sidetone, value);
        case ui::CwRow::Pitch: return change(RadioSetting::CwPitch, value);
        case ui::CwRow::FilterFollows: break;
    }
    const Reason refused = change(RadioSetting::FilterFollowsVfo, value);
    if (refused != Reason::None) return refused;
    settings_in_use().auto_filter_b_split_cw_enabled = value != 0;  // ARCI does not keep it
    settings_in_use_save();
    return Reason::None;
}

Reason change_audio(ui::AudioRow row, int value) {
    switch (row) {
        case ui::AudioRow::UsbInput: return change(RadioSetting::UsbInput, value);
        case ui::AudioRow::UsbOutput: return change(RadioSetting::UsbOutput, value);
        case ui::AudioRow::Acc2Input: return change(RadioSetting::Acc2Input, value);
        case ui::AudioRow::Acc2Output: return change(RadioSetting::Acc2Output, value);
        case ui::AudioRow::FmMicGain: break;
    }
    return change(RadioSetting::FmMicGain, value);
}

void change_auto_information(ui::AutoInformation wanted) {
    const cat_ai_mode_t mode = wanted == ui::AutoInformation::Off  ? AI_MODE_OFF
                               : wanted == ui::AutoInformation::On ? AI_MODE_ON
                                                                   : AI_MODE_ON_BACKUP;
    if (const esp_err_t error = cat_polling_set_ai_mode(mode); error != ESP_OK) {
        ESP_LOGW(kTag, "AI mode not sent: %s", esp_err_to_name(error));
        return;
    }
    settings_in_use().ai_mode = mode;
    settings_in_use_save();
}

// One choice for two settings: only one of the two may add the offset
Reason change_transverter(ui::TransverterOffset wanted) {
    if (const Reason reason = why_no_change(of_arci(radio_access())); reason != Reason::None) return reason;
    const Reason refused = change(RadioSetting::TransverterByArci, wanted == ui::TransverterOffset::AddedByArci);
    if (refused != Reason::None) return refused;
    const bool by_display = wanted == ui::TransverterOffset::AddedByDisplay;
    if (settings_in_use().xvtr_offset_mix_enabled == by_display) return Reason::None;
    settings_in_use().xvtr_offset_mix_enabled = by_display;
    settings_in_use_save();
    // The offset is added when a frequency arrives. After the answer of ARCI the radio model asks once more
    cat_request_transverter_display_refresh();
    return Reason::None;
}

Reason change_cat(ui::CatRow row, int value) {
    switch (row) {
        case ui::CatRow::RadioLink:
        case ui::CatRow::Restart: break;  // The view asks before it restarts
        case ui::CatRow::AutoInformation:
            if (radio_access().remote_lost) return Reason::RemoteLost;
            change_auto_information(static_cast<ui::AutoInformation>(value));
            break;
        case ui::CatRow::Polling:
            settings_in_use().cat_polling_enabled = value != 0;
            cat_polling_set_user_override(value != 0);
            settings_in_use_save();
            break;
        case ui::CatRow::ArciUpdates: return change(RadioSetting::UpdatesFromArci, value);
        case ui::CatRow::Transverter: return change_transverter(static_cast<ui::TransverterOffset>(value));
    }
    return Reason::None;
}

// Where the listening filter is heard. A setting of the display, which the client is told
[[maybe_unused]] void change_listen_sound(ui::AudioClientRow row, int value) {
    user_settings_t &settings = settings_in_use();
    const auto wanted = static_cast<ui::ListenSound>(value);
    if (row == ui::AudioClientRow::ListenSpeaker) {
        settings.listen_speaker = wanted;
        lv_subject_set_int(&radio_listen_speaker_subject, value);
    } else {
        settings.listen_usb = wanted;
        lv_subject_set_int(&radio_listen_usb_subject, value);
    }
    remote_listen_outputs(settings.listen_speaker == ui::ListenSound::Filtered,
                          settings.listen_usb == ui::ListenSound::Filtered);
    settings_in_use_save();
}

// The CW and audio pages of a build with the client: the radio's rows among the client's own
[[maybe_unused]] Reason change_cw_client(ui::CwClientRow row, int value) {
    switch (row) {
        case ui::CwClientRow::KeyerSpeed: return change(RadioSetting::KeyingSpeed, value);
        case ui::CwClientRow::KeyJack: {
            const bool straight = value == static_cast<int>(ui::KeyJack::Straight);
            // The paddle's direction first, so that it is there when the paddle holds again
            if (!straight) remote_set(ui::RemoteSetting::PaddleReverse, value);
            remote_set(ui::RemoteSetting::StraightKey, straight);
            break;
        }
        case ui::CwClientRow::FilterFollows: return change_cw(ui::CwRow::FilterFollows, value);
        case ui::CwClientRow::Sidetone: return change_cw(ui::CwRow::Sidetone, value);
        case ui::CwClientRow::Pitch: return change_cw(ui::CwRow::Pitch, value);
        case ui::CwClientRow::DisplaySidetone: remote_set(ui::RemoteSetting::SidetoneVolume, value); break;
        case ui::CwClientRow::SidetonePitch: remote_set(ui::RemoteSetting::SidetonePitchHz, value); break;
        case ui::CwClientRow::SidetoneToPc: remote_set(ui::RemoteSetting::SidetoneToPc, value); break;
    }
    return Reason::None;
}

[[maybe_unused]] Reason change_audio_client(ui::AudioClientRow row, int value) {
    switch (row) {
        case ui::AudioClientRow::MicGain: remote_set(ui::RemoteSetting::MicGainDb, value); break;
        case ui::AudioClientRow::FmMicGain: return change_audio(ui::AudioRow::FmMicGain, value);
        case ui::AudioClientRow::RadioUsbInput: return change_audio(ui::AudioRow::UsbInput, value);
        case ui::AudioClientRow::Acc2Input: return change_audio(ui::AudioRow::Acc2Input, value);
        case ui::AudioClientRow::SpeakerVolume: remote_set(ui::RemoteSetting::SpeakerVolume, value); break;
        case ui::AudioClientRow::PcUsbVolume: remote_set(ui::RemoteSetting::PcVolume, value); break;
        case ui::AudioClientRow::RadioUsbOutput: return change_audio(ui::AudioRow::UsbOutput, value);
        case ui::AudioClientRow::Acc2Output: return change_audio(ui::AudioRow::Acc2Output, value);
        case ui::AudioClientRow::FullDuplex: remote_set(ui::RemoteSetting::FullDuplex, value); break;
        case ui::AudioClientRow::PttOffMute: remote_set(ui::RemoteSetting::PttOffMuteMs, value); break;
        case ui::AudioClientRow::ListenSpeaker:
        case ui::AudioClientRow::ListenPcUsb: change_listen_sound(row, value); break;
    }
    return Reason::None;
}
}  // namespace

ui::Reason change_setting(ui::Section section, int row, int value) {
    using ui::Section;
    if constexpr (kRemoteBuilt) {
        if (section == Section::Cw) return change_cw_client(static_cast<ui::CwClientRow>(row), value);
        if (section == Section::Audio) {
            const ui::AudioClientList list = ui::audio_client_list(remote_now().usb_sound);
            return change_audio_client(list.rows[static_cast<size_t>(row)], value);
        }
    }
    switch (section) {
        case Section::Display: change_display(static_cast<ui::DisplayRow>(row), value); break;
        case Section::Audio: return change_audio(static_cast<ui::AudioRow>(row), value);
        case Section::Cw: return change_cw(static_cast<ui::CwRow>(row), value);
        case Section::Waterfall: change_waterfall(ui::waterfall_row(row, kRemoteBuilt), value); break;
        case Section::Antennas: return change_antennas(static_cast<ui::AntennasRow>(row), value);
        case Section::Cat: return change_cat(static_cast<ui::CatRow>(row), value);
        case Section::Macros:
        case Section::Remote: break;  // Its touches go to remote_view
    }
    return Reason::None;
}

int brightness_percent(uint8_t level) {
    return std::max(kLowestPercent, (level * 100 + kFullLevel / 2) / kFullLevel);
}
