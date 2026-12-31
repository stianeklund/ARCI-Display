// remote_client.h on top of the client in components/rrc_client
#include <cstring>
#include <utility>

#include "esp_log.h"
#include "esp_lvgl_port.h"
#include "radio/arci_tx_limit.h"
#include "radio/radio_subject_updater.h"
#include "remote/remote_client.h"
#include "remote/remote_cw.h"
#include "remote/remote_rrc.h"
#include "rrc_client.h"
#include "sdkconfig.h"
#include "uart.h"

namespace {
constexpr char kTag[] = "REMOTE";
constexpr uint32_t kQueueWaitMs = 100;
#if CONFIG_RRC_USB_AUDIO
constexpr bool kUsbSound = true;
#else
constexpr bool kUsbSound = false;
#endif

// The screens have their own types, so they also build without the client. These must say the same
static_assert(ui::kRemoteProfiles == rrc::kProfiles && ui::kRemoteNameMax == rrc::kProfileNameMax &&
              ui::kRemoteHostMax == rrc::kHostMax && ui::kRemoteUserMax == rrc::kUserMax &&
              ui::kRemotePasswordMax == rrc::kPasswordMax);
static_assert(ui::kRemoteSettings == rrc::kSettings);

template <typename Ours, typename Theirs>
constexpr bool same(Ours ours, Theirs theirs) { return static_cast<int>(ours) == static_cast<int>(theirs); }

static_assert(same(ui::RemoteState::Off, rrc::ClientState::kIdle) &&
              same(ui::RemoteState::Resolving, rrc::ClientState::kResolving) &&
              same(ui::RemoteState::Calling, rrc::ClientState::kCalling) &&
              same(ui::RemoteState::Connected, rrc::ClientState::kInCall) &&
              same(ui::RemoteState::Error, rrc::ClientState::kError));
static_assert(same(ui::RemoteReason::None, rrc::ClientReason::kNone) &&
              same(ui::RemoteReason::NameNotFound, rrc::ClientReason::kNameNotResolved) &&
              same(ui::RemoteReason::NoAnswer, rrc::ClientReason::kNoAnswer) &&
              same(ui::RemoteReason::Rejected, rrc::ClientReason::kRejected) &&
              same(ui::RemoteReason::WrongPassword, rrc::ClientReason::kWrongPassword) &&
              same(ui::RemoteReason::HungUp, rrc::ClientReason::kRemoteHangup) &&
              same(ui::RemoteReason::NetworkDown, rrc::ClientReason::kNetworkDown) &&
              same(ui::RemoteReason::AudioLost, rrc::ClientReason::kAudioLost) &&
              same(ui::RemoteReason::Stalled, rrc::ClientReason::kStalled) &&
              same(ui::RemoteReason::TxLimit, rrc::ClientReason::kTxLimit));
static_assert(same(ui::RemoteSetting::ConnectAtStart, rrc::Setting::kConnectAtStart) &&
              same(ui::RemoteSetting::SpeakerVolume, rrc::Setting::kSpeakerVolume) &&
              same(ui::RemoteSetting::SidetoneVolume, rrc::Setting::kSidetoneVolume) &&
              same(ui::RemoteSetting::KeyDelayMs, rrc::Setting::kKeyDelayMs) &&
              same(ui::RemoteSetting::PaddleReverse, rrc::Setting::kPaddleReverse) &&
              same(ui::RemoteSetting::MicGainDb, rrc::Setting::kMicGainDb) &&
              same(ui::RemoteSetting::TxLimitS, rrc::Setting::kTxLimitS) &&
              same(ui::RemoteSetting::JitterMs, rrc::Setting::kJitterMs) &&
              same(ui::RemoteSetting::SidetonePitchHz, rrc::Setting::kSidetonePitchHz) &&
              same(ui::RemoteSetting::SidetoneToPc, rrc::Setting::kSidetoneToPc) &&
              same(ui::RemoteSetting::StraightKey, rrc::Setting::kStraightKey) &&
              same(ui::RemoteSetting::FullDuplex, rrc::Setting::kFullDuplex) &&
              same(ui::RemoteSetting::PttOffMuteMs, rrc::Setting::kPttOffMuteMs) &&
              same(ui::RemoteSetting::PcVolume, rrc::Setting::kPcVolume));
static_assert(ui::kRemotePitchOfRadio == rrc::kSidetonePitchOfRadio);
static_assert(rrc::setting_range(rrc::Setting::kTxLimitS).min >= radio::kArciTxLimitMinS &&
              rrc::setting_range(rrc::Setting::kTxLimitS).max <= radio::kArciTxLimitMaxS);

// Every value that a page offers is one the client takes
constexpr bool ranges_fit() {
    for (size_t i = 0; i < ui::kRemoteSettings; i++) {
        const ui::SliderRange ours = ui::remote_range(static_cast<ui::RemoteSetting>(i));
        const rrc::SettingRange theirs = rrc::setting_range(static_cast<rrc::Setting>(i));
        if (!theirs.holds(ours.min) || !theirs.holds(ours.max) || ours.step % theirs.step != 0) return false;
    }
    return true;
}
static_assert(ranges_fit());

ui::RemoteStatus status_of(const rrc::ConnectionStatus &status) {
    return {.state = static_cast<ui::RemoteState>(status.state),
            .reason = static_cast<ui::RemoteReason>(status.reason),
            .last_error = static_cast<ui::RemoteReason>(status.last_error),
            .coding_rate_hz = status.coding_rate_hz};
}

// Written and read in the LVGL task: the event handler sends its copy through the queue of the subjects
ui::RemoteStatus s_status;
lv_subject_t s_status_subject;

// The screens observe the status before remote_start() runs, so who comes first sets it up. With the LVGL lock
void init_status_subject() {
    static bool done = false;
    if (done) return;
    lv_subject_init_pointer(&s_status_subject, &s_status);
    done = true;
}

radio::ArciTxLimit s_arci_tx_limit;  // LVGL task only

// Also does nothing before the client has read its settings. The next call of remote_follow_arci() tries again
void tell_arci_tx_limit() {
    rrc::CommonSettings common;
    if (!s_arci_tx_limit.due() || rrc_client_read_settings(&common) != ESP_OK) return;
    s_arci_tx_limit.tell(common.tx_limit_s, [](const char *message) { return uart_write_message(message) == ESP_OK; });
}

// From the event task, and from the LVGL task when a page asks
void give_up_if_refused(const ui::RemoteStatus &status) {
    if (ui::must_disconnect(status)) rrc_client_disconnect();
}

// In the event task, which runs above the audio: only passes the news on. A status is told once, and a lost one would
// leave the mark of the screen wrong, so it waits for a full queue
void on_status(void *, esp_event_base_t, int32_t, void *data) {
    const ui::RemoteStatus status = status_of(*static_cast<const rrc::ConnectionStatus *>(data));
    give_up_if_refused(status);
    if (!radio_subject_set_pointer_async_wait(&s_status_subject, &status, sizeof status, kQueueWaitMs)) {
        ESP_LOGW(kTag, "A status of the call was not passed on");
    }
}

template <size_t N, size_t M>
void copy_text(char (&to)[N], const std::array<char, M> &from) {
    static_assert(N == M);
    std::memcpy(to, from.data(), N);
}

template <size_t N, size_t M>
void copy_text(std::array<char, N> &to, const char (&from)[M]) {
    static_assert(N == M);
    std::memcpy(to.data(), from, N);
}
}  // namespace

void remote_read(ui::RemoteData &data) {
    data.status = s_status;
    data.audio_loss = rrc_client_audio_loss();
    data.usb_sound = kUsbSound;
    rrc::CommonSettings common;
    if (rrc_client_read_settings(&common) == ESP_OK) {
        data.selected = common.selected_profile;
        for (size_t i = 0; i < ui::kRemoteSettings; i++) {
            data.settings[i] = rrc::setting_value(common, static_cast<rrc::Setting>(i));
        }
    } else {
        data.settings.fill(-1);
    }
    for (int i = 0; i < ui::kRemoteProfiles; i++) {
        ui::RemoteProfile &to = data.profiles[i];
        rrc::Profile from;
        if (rrc_client_read_profile(i, &from) != ESP_OK) {
            to = {};
            continue;
        }
        copy_text(to.name, from.name);
        copy_text(to.host, from.host);
        copy_text(to.user, from.user);
        to.password_set = from.password_set;
    }
}

void remote_refresh_status() {
    const ui::RemoteStatus before = std::exchange(s_status, status_of(rrc_client_status()));
    give_up_if_refused(s_status);
    if (s_status != before) lv_subject_notify(&s_status_subject);
}

ui::RemoteStatus remote_status() { return s_status; }

void remote_observe(lv_observer_cb_t callback, lv_obj_t *owner) {
    init_status_subject();
    lv_subject_add_observer_obj(&s_status_subject, callback, owner, nullptr);
}

bool remote_connect(bool on) { return (on ? rrc_client_connect() : rrc_client_disconnect()) == ESP_OK; }

void remote_set(ui::RemoteSetting setting, int value) {
    const esp_err_t error = rrc_client_set(static_cast<rrc::Setting>(setting), value);
    if (error != ESP_OK) {
        ESP_LOGW(kTag, "Setting %d not stored: %s", static_cast<int>(setting), esp_err_to_name(error));
    } else if (setting == ui::RemoteSetting::TxLimitS) {
        s_arci_tx_limit.forgotten();
        tell_arci_tx_limit();
    }
}

void remote_follow_arci(bool heard, bool started) {
    s_arci_tx_limit.link(heard);
    if (started) s_arci_tx_limit.forgotten();
    tell_arci_tx_limit();
}

bool remote_select_profile(int index) { return rrc_client_select_profile(index) == ESP_OK; }

bool remote_save_profile(int index, const ui::RemoteProfile &profile, const char *password) {
    rrc::ProfileUpdate update = {.profile = {}, .password = password};
    // The ports are not on the page, so they stay as they are
    if (rrc_client_read_profile(index, &update.profile) != ESP_OK) return false;
    copy_text(update.profile.name, profile.name);
    copy_text(update.profile.host, profile.host);
    copy_text(update.profile.user, profile.user);
    const esp_err_t error = rrc_client_write_profile(index, update);
    if (error != ESP_OK) ESP_LOGW(kTag, "Profile %d not stored: %s", index + 1, esp_err_to_name(error));
    return error == ESP_OK;
}

void remote_set_cw(int speed_wpm, int pitch_hz) {
    const esp_err_t error = rrc_client_set_cw(static_cast<uint8_t>(speed_wpm), static_cast<uint16_t>(pitch_hz));
    if (error != ESP_OK) ESP_LOGD(kTag, "CW speed and pitch not taken: %s", esp_err_to_name(error));
}

void remote_listen(uint16_t low_hz, uint16_t high_hz) {
    const esp_err_t error = rrc_client_set_listen_filter(low_hz, high_hz);
    if (error != ESP_OK) ESP_LOGW(kTag, "Listening filter %u to %u Hz not taken: %s", low_hz, high_hz, esp_err_to_name(error));
}

void remote_listen_off() { rrc_client_listen_filter_off(); }

void remote_listen_outputs(bool speaker, bool usb) { rrc_client_set_listen_outputs(speaker, usb); }

void remote_start(i2c_master_bus_handle_t i2c_bus) {
    if (lvgl_port_lock(0)) {
        init_status_subject();
        lvgl_port_unlock();
    }
    // Before the start, which may already connect
    esp_err_t error = esp_event_handler_register(RRC_CLIENT_EVENT, RRC_CLIENT_EVENT_STATUS, on_status, nullptr);
    if (error != ESP_OK) ESP_LOGE(kTag, "The status is not followed: %s", esp_err_to_name(error));
    error = rrc_client_start(i2c_bus);
    if (error != ESP_OK) {
        ESP_LOGE(kTag, "The client did not start: %s", esp_err_to_name(error));
        return;
    }
    if (lvgl_port_lock(0)) {
        remote_refresh_status();
        remote_cw_follow();
        tell_arci_tx_limit();  // ARCI can have been heard before the settings could be read
        lvgl_port_unlock();
    }
}
