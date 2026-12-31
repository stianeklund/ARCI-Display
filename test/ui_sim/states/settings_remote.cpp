// The settings of a build with the client of a radio unit: its own page, its editor, and the rows it adds. All names,
// addresses and passwords here are made up
#include <cstdio>
#include <cstring>

#include "settings/remote_editor.h"
#include "settings/section_display.h"
#include "settings/section_meters.h"
#include "settings/section_remote.h"
#include "settings/section_remote_levels.h"
#include "settings/setting_columns.h"
#include "settings/settings_frame.h"
#include "states.h"

using namespace ui;

namespace {

SettingsFrame frame;
SettingColumns columns;
RemoteEditor editor;
RemoteData data;  // The rows point into it

void show_page(lv_obj_t *screen, Section section, const PageSpec &page, std::span<const RowValue> values,
               int chosen = 0) {
    frame.create(screen, {}, {[](void *) {}}, true);
    frame.show_section(section);
    frame.show_message(message_for(values));
    columns.open(screen, page, chosen, {}, {[](void *, int) {}});
    columns.show(values);
}

RemoteData set_up() {
    RemoteData set_up;
    set_up.profiles[0] = {.name = "Home", .host = "radio.example.net", .user = "operator", .password_set = true};
    set_up.value(RemoteSetting::ConnectAtStart) = 1;
    set_up.value(RemoteSetting::SpeakerVolume) = 12;
    set_up.value(RemoteSetting::SidetoneVolume) = 8;
    set_up.value(RemoteSetting::SidetonePitchHz) = 600;
    set_up.value(RemoteSetting::SidetoneToPc) = 14;
    set_up.value(RemoteSetting::KeyDelayMs) = 50;
    set_up.value(RemoteSetting::PaddleReverse) = 0;
    set_up.value(RemoteSetting::StraightKey) = 0;
    set_up.value(RemoteSetting::MicGainDb) = 24;
    set_up.value(RemoteSetting::TxLimitS) = 300;
    set_up.value(RemoteSetting::JitterMs) = 60;
    set_up.value(RemoteSetting::FullDuplex) = 0;
    set_up.value(RemoteSetting::PttOffMuteMs) = 100;
    return set_up;
}

}  // namespace

bool show_remote(lv_obj_t *screen, const char *state) {
    const auto is = [state](const char *name) { return std::strcmp(state, name) == 0; };
    const auto page = [&](const RemoteStatus &status, int selected = 0, RemoteRow chosen = RemoteRow::Connection) {
        data = set_up();
        data.status = status;
        data.selected = selected;
        show_page(screen, Section::Remote, remote_page(), remote_rows(data), static_cast<int>(chosen));
    };
    const auto edit = [&](RemoteField field, KeyboardLayer layer, const char *typed_password) {
        RemoteDraft draft = draft_of(0, set_up().profiles[0]);
        std::snprintf(draft.password, sizeof draft.password, "%s", typed_password);
        use_field(draft, field, static_cast<int>(kRemoteHostMax));
        draft.layer = layer;
        editor.create(screen, draft, {});
    };
    const RadioAccess radio;

    if (is("Settings_remote_connected")) {
        page({.state = RemoteState::Connected, .coding_rate_hz = 16000});
    } else if (is("Settings_remote_loss")) {
        data = set_up();
        data.status = {.state = RemoteState::Connected, .coding_rate_hz = 16000};
        data.audio_loss = 3;
        show_page(screen, Section::Remote, remote_page(), remote_rows(data));
    } else if (is("Settings_remote_wrong_password")) {
        page({.last_error = RemoteReason::WrongPassword});
    } else if (is("Settings_remote_no_answer")) {
        page({.state = RemoteState::Error, .reason = RemoteReason::NoAnswer, .last_error = RemoteReason::NoAnswer});
    } else if (is("Settings_remote_off")) {
        page({});
    } else if (is("Settings_remote_no_address")) {
        page({}, 1);
    } else if (is("Settings_remote_profile")) {
        page({}, 0, RemoteRow::Profile);
    } else if (is("Settings_remote_jitter")) {
        page({.state = RemoteState::Connected, .coding_rate_hz = 16000}, 0, RemoteRow::JitterBuffer);
    } else if (std::strncmp(state, "Settings_remote_CW", 18) == 0) {
        const CwValues cw = {.sidetone = 5, .pitch_hz = 700, .filter_follows = true, .speed_wpm = 22, .radio = radio};
        data = set_up();
        data.usb_sound = !is("Settings_remote_CW");  // The firmware has the USB sound card
        const CwClientRow chosen = is("Settings_remote_CW_KEY_jack")         ? CwClientRow::KeyJack
                                   : is("Settings_remote_CW_display_volume") ? CwClientRow::DisplaySidetone
                                                                             : CwClientRow::KeyerSpeed;
        static CwClientRows values;  // The rows point into it
        values = cw_client_rows(cw, data);
        show_page(screen, Section::Cw, cw_client_page(data.usb_sound), values, static_cast<int>(chosen));
    } else if (std::strncmp(state, "Settings_remote_audio", 21) == 0) {
        const AudioValues audio = {.usb_input = 5, .usb_output = 5, .acc2_input = 5, .acc2_output = 5, .fm_mic_gain = 2};
        data = set_up();
        data.usb_sound = true;
        data.value(RemoteSetting::FullDuplex) = is("Settings_remote_audio_full_duplex");
        const AudioClientRow chosen = is("Settings_remote_audio_full_duplex")     ? AudioClientRow::FullDuplex
                                      : is("Settings_remote_audio_mute_delay")    ? AudioClientRow::PttOffMute
                                      : is("Settings_remote_audio_listen_speaker") ? AudioClientRow::ListenSpeaker
                                      : is("Settings_remote_audio_listen_usb")     ? AudioClientRow::ListenUsb
                                      : is("Settings_remote_audio_listen_view")    ? AudioClientRow::ListenView
                                                                                  : AudioClientRow::MicGain;
        show_page(screen, Section::Audio, audio_client_page(data.usb_sound), audio_client_rows(audio, data),
                  static_cast<int>(chosen));
    } else if (std::strncmp(state, "Settings_remote_display_deck_size", 33) == 0) {
        // The deck size: with the small waterfall, and dim with the large one, its value kept
        static std::array<RowValue, kDisplayRows> values;
        const bool dead = is("Settings_remote_display_deck_size_without_small_waterfall");
        values = display_rows({.brightness = 78,
                               .waterfall = dead ? Waterfall::Large : Waterfall::Small,
                               .deck_size = dead ? DeckSize::Tall : DeckSize::Slim});
        show_page(screen, Section::Display, display_page(true), values, static_cast<int>(DisplayRow::DeckSize));
    } else if (std::strncmp(state, "Settings_remote_display", 23) == 0) {
        // The colors of the waterfall, which only this build has: chosen, and dead without Waterfall
        static std::array<RowValue, kDisplayRows> values;
        const bool dead = is("Settings_remote_display_without_waterfall");
        values = display_rows({.brightness = 78,
                               .waterfall = dead ? Waterfall::Off : Waterfall::Large,
                               .sound_colors = SoundColors::Classic});
        show_page(screen, Section::Display, display_page(true), values, static_cast<int>(DisplayRow::WaterfallColors));
    } else if (std::strncmp(state, "Settings_remote_meters", 22) == 0) {
        const bool waterfall = is("Settings_remote_meters_waterfall");
        const bool large = is("Settings_remote_meters_waterfall_large");
        const bool on = is("Settings_remote_meters_tx_wave");
        const bool off = is("Settings_remote_meters_tx_wave_off");
        const bool dead = is("Settings_remote_meters_tx_wave_without_waterfall");  // It is on, and kept
        static std::array<RowValue, kMeterRows> values;  // The rows point into it
        const Waterfall shown = large                      ? Waterfall::Large
                                : waterfall || on || off ? Waterfall::Small
                                                         : Waterfall::Off;
        values = meter_rows({.waterfall = shown, .tx_wave = on || dead});
        const MeterRow chosen = waterfall || large  ? MeterRow::Waterfall
                                : on || off || dead ? MeterRow::TxWave
                                                    : MeterRow::MetersAtTop;
        show_page(screen, Section::Meters, meters_page(true), values, static_cast<int>(chosen));
    } else if (std::strncmp(state, "Settings_remote_sound", 21) == 0) {
        // How the picture of the sound is drawn: other values than the ones it comes with, and dead without Waterfall
        static std::array<RowValue, kMeterRows> values;
        const bool dead = is("Settings_remote_sound_without_waterfall");
        values = meter_rows({.waterfall = dead ? Waterfall::Off : Waterfall::Large,
                             .sound_gain_db = 6,
                             .sound_contrast = 8,
                             .sound_averaging = SoundAveraging::Medium,
                             .sound_flatten = is("Settings_remote_sound_flatten") ? SoundFlatten::Auto : SoundFlatten::On,
                             .sound_speed = SoundSpeed::Slow,
                             .sound_cleaning = SoundCleaning::Low});
        const MeterRow chosen = is("Settings_remote_sound_averaging")  ? MeterRow::SoundAveraging
                                : is("Settings_remote_sound_flatten")  ? MeterRow::SoundFlatten
                                : is("Settings_remote_sound_cleaning") ? MeterRow::SoundCleaning
                                                                       : MeterRow::SoundGain;
        show_page(screen, Section::Meters, meters_page(true), values, static_cast<int>(chosen));
    } else if (is("Settings_radio_unit_address")) {
        edit(RemoteField::Address, KeyboardLayer::Lower, "");
    } else if (is("Settings_radio_unit_password")) {
        edit(RemoteField::Password, KeyboardLayer::Upper, "Example7");
    } else if (is("Settings_radio_unit_symbols")) {
        edit(RemoteField::Password, KeyboardLayer::Symbols, "Example7");
    } else {
        return false;
    }
    return true;
}
