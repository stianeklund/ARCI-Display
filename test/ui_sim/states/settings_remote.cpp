// The settings of a build with the client of a radio unit: its own page, its editor, and the rows it adds. All names,
// addresses and passwords here are made up
#include <cstdio>
#include <cstring>

#include "settings/remote_editor.h"
#include "settings/section_cat.h"
#include "settings/section_display.h"
#include "settings/section_remote.h"
#include "settings/section_remote_levels.h"
#include "settings/section_waterfall.h"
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
    set_up.value(RemoteSetting::PcVolume) = 20;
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

// Other values than the ones it comes with, so that each row about the signal shows what it changes
constexpr WaterfallValues kTuned = {.waterfall = Waterfall::Large,
                                    .sound_speed = SoundSpeed::Slow,
                                    .sound_gain_db = 6,
                                    .sound_contrast = 8,
                                    .sound_averaging = SoundAveraging::Medium,
                                    .sound_flatten = SoundFlatten::On,
                                    .sound_cleaning = SoundCleaning::Low};

constexpr WaterfallValues tuned(Waterfall waterfall, SoundFlatten flatten = SoundFlatten::On) {
    WaterfallValues values = kTuned;
    values.waterfall = waterfall;
    values.sound_flatten = flatten;
    return values;
}

// The page Waterfall: what follows "Settings_remote_waterfall" in the name, the chosen row and the values
constexpr struct {
    const char *name;
    WaterfallRow chosen;
    WaterfallValues values;
} kWaterfallStates[] = {
    {"", WaterfallRow::Waterfall, {}},
    {"_small", WaterfallRow::Waterfall, {.waterfall = Waterfall::Small}},
    {"_large", WaterfallRow::Waterfall, {.waterfall = Waterfall::Large}},
    {"_deck_size", WaterfallRow::DeckSize, {.waterfall = Waterfall::Small}},
    {"_deck_size_without_small_waterfall", WaterfallRow::DeckSize,
     {.waterfall = Waterfall::Large, .deck_size = DeckSize::Tall}},
    {"_colors", WaterfallRow::SoundColors, {.waterfall = Waterfall::Large, .sound_colors = SoundColors::Classic}},
    {"_colors_without_waterfall", WaterfallRow::SoundColors, {.sound_colors = SoundColors::Classic}},
    {"_tx_wave", WaterfallRow::TxWave, {.waterfall = Waterfall::Small, .tx_wave = true}},
    {"_tx_wave_off", WaterfallRow::TxWave, {.waterfall = Waterfall::Small}},
    {"_tx_wave_without_waterfall", WaterfallRow::TxWave, {.tx_wave = true}},  // It is on, and kept
    {"_listen_view", WaterfallRow::ListenView, {}},  // Never dim
    {"_gain", WaterfallRow::SoundGain, kTuned},
    {"_gain_without_waterfall", WaterfallRow::SoundGain, tuned(Waterfall::Off)},
    {"_averaging", WaterfallRow::SoundAveraging, kTuned},
    {"_flatten", WaterfallRow::SoundFlatten, tuned(Waterfall::Large, SoundFlatten::Auto)},
    {"_cleaning", WaterfallRow::SoundCleaning, kTuned},
};

bool show_waterfall(lv_obj_t *screen, const char *state) {
    constexpr const char kPrefix[] = "Settings_remote_waterfall";
    if (std::strncmp(state, kPrefix, sizeof kPrefix - 1) != 0) return false;
    for (const auto &picture : kWaterfallStates) {
        if (std::strcmp(state + sizeof kPrefix - 1, picture.name) != 0) continue;
        static std::array<RowValue, kWaterfallRows> values;  // The rows point into it
        values = waterfall_rows(picture.values);
        show_page(screen, Section::Waterfall, waterfall_page(), values, static_cast<int>(picture.chosen));
        return true;
    }
    return false;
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

    if (show_waterfall(screen, state)) {
        return true;
    } else if (is("Settings_remote_connected")) {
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
        const CwClientRow chosen = is("Settings_remote_CW_KEY_jack")          ? CwClientRow::KeyJack
                                   : is("Settings_remote_CW_display_volume")  ? CwClientRow::DisplaySidetone
                                   : is("Settings_remote_CW_PC_USB_sidetone") ? CwClientRow::SidetoneToPc
                                                                              : CwClientRow::KeyerSpeed;
        static CwClientRows values;  // The rows point into it
        values = cw_client_rows(cw, data);
        show_page(screen, Section::Cw, cw_client_page(data.usb_sound), values, static_cast<int>(chosen));
    } else if (std::strncmp(state, "Settings_remote_audio", 21) == 0) {
        const AudioValues audio = {.usb_input = 5, .usb_output = 5, .acc2_input = 5, .acc2_output = 5, .fm_mic_gain = 2};
        data = set_up();
        data.usb_sound = true;
        data.value(RemoteSetting::FullDuplex) = is("Settings_remote_audio_full_duplex");
        const AudioClientRow chosen =
            is("Settings_remote_audio_full_duplex")      ? AudioClientRow::FullDuplex
            : is("Settings_remote_audio_mute_delay")     ? AudioClientRow::PttOffMute
            : is("Settings_remote_audio_listen_speaker") ? AudioClientRow::ListenSpeaker
            : is("Settings_remote_audio_listen_usb")     ? AudioClientRow::ListenPcUsb
            : is("Settings_remote_audio_PC_USB_volume")  ? AudioClientRow::PcUsbVolume
            : is("Settings_remote_audio_Radio_USB_RX")   ? AudioClientRow::RadioUsbOutput
                                                         : AudioClientRow::MicGain;
        static AudioClientRows values;  // The rows point into it
        values = audio_client_rows(audio, data);
        show_page(screen, Section::Audio, audio_client_page(data.usb_sound), values,
                  static_cast<int>(audio_client_list(data.usb_sound).place(chosen)));
    } else if (is("Settings_remote_display")) {
        static std::array<RowValue, kDisplayRows> values;
        values = display_rows({.brightness = 78});
        show_page(screen, Section::Display, display_page(), values, static_cast<int>(DisplayRow::MetersAtTop));
    } else if (is("Settings_remote_CAT")) {
        const auto values = cat_rows(
            {.auto_information = AutoInformation::On, .arci_updates = true, .transverter = TransverterOffset::Off});
        show_page(screen, Section::Cat, cat_page(), values);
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
