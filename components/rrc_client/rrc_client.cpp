#include "rrc_client.h"

#include <array>
#include <atomic>
#include <cinttypes>
#include <cstring>

#include "audio_loop.h"
#include "board_audio.h"
#include "call_test.h"
#include "connection.h"
#include "cw_test.h"
#include "engine.h"
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_wifi.h"
#include "key_inputs.h"
#include "keying_probe.h"
#include "keying_self_test.h"
#include "listen_filter.h"
#include "load_test.h"
#include "sdkconfig.h"
#include "settings_model.h"
#include "settings_store.h"
#include "sidetone.h"
#include "sound_tap.h"
#include "transmit_test.h"
#include "usb_sound.h"

namespace rrc {
namespace {

constexpr const char *TAG = "RRC_CLIENT";

#if CONFIG_RRC_PADDLE_REVERSE
constexpr bool kPaddleReverse = true;
#else
constexpr bool kPaddleReverse = false;
#endif

#if CONFIG_RRC_TRANSMIT
constexpr bool kTransmit = true;
#else
constexpr bool kTransmit = false;
#endif

#if CONFIG_RRC_CONNECT_AT_START
constexpr bool kConnectAtStart = true;
#else
constexpr bool kConnectAtStart = false;
#endif

#if CONFIG_RRC_TRANSMIT_TEST
constexpr bool kTransmitTest = true;
#else
constexpr bool kTransmitTest = false;
#endif

constexpr uint32_t kReportStackBytes = 3072;
constexpr UBaseType_t kReportPriority = 2;  // Writing the log may take long
constexpr BaseType_t kCore = 0;
constexpr TickType_t kReportTicks = pdMS_TO_TICKS(10'000);

// The options of the menu "OpenRRC client": what a board with nothing stored starts with
SettingsData default_options() {
    return default_settings({.host = CONFIG_RRC_HOST,
                             .user = CONFIG_RRC_USER,
                             .password = CONFIG_RRC_PASSWORD,
                             .connect_at_start = kConnectAtStart,
                             .speaker_percent = CONFIG_RRC_SPEAKER_VOLUME,
                             .paddle_reverse = kPaddleReverse,
                             .mic_gain_db = CONFIG_RRC_MIC_GAIN_DB,
                             .tx_limit_s = CONFIG_RRC_TX_LIMIT_S});
}

struct Client {
    SettingsStore settings{default_options(),
                           {.speed_wpm = CONFIG_RRC_KEYER_SPEED_WPM, .pitch_hz = CONFIG_RRC_SIDETONE_HZ}};
    board_audio::Codec codec;
    Sidetone sidetone;
    KeyingProbe probe;
    Engine engine{sidetone, probe, settings};
    UsbSound usb;
    SoundTap sound;
    ListenFilter listen;  // Here, so that it holds over calls and profiles
    AudioLoop audio{codec, sidetone, probe, usb, sound};
    Connection connection{sidetone, settings, listen};
    StaticTask_t report_task_memory{};
    std::atomic<bool> ready{false};   // The settings are read
    std::atomic<bool> online{false};  // The connection runs
    bool started = false;
};

Client &instance() {
    static Client client;  // In internal RAM, with the tasks' control blocks and most of their stacks
    return client;
}

std::atomic<void (*)(const AudioCounters &)> report_hook{nullptr};

void report_task(void *context) {
    Client &client = *static_cast<Client *>(context);
    uint32_t dropped_seen = 0;
    uint32_t errors_seen = 0;
    Connection::Losses seen;
    TickType_t last_wake = xTaskGetTickCount();
    while (true) {
        vTaskDelayUntil(&last_wake, kReportTicks);
        const uint32_t dropped = client.engine.dropped_ticks();
        if (dropped != dropped_seen) {
            ESP_LOGW(TAG, "The engine stalled: %" PRIu32 " keyer ticks dropped", dropped - dropped_seen);
            dropped_seen = dropped;
        }
        const uint32_t errors = client.audio.errors();
        if (errors != errors_seen) {
            ESP_LOGW(TAG, "The codec did not take or give data %" PRIu32 " times", errors - errors_seen);
            errors_seen = errors;
        }
        const Connection::Losses losses = client.online ? client.connection.losses() : Connection::Losses{};
        if (losses != seen) {
            seen = losses;
            ESP_LOGW(TAG,
                     "Lost since the start: datagrams %" PRIu32 " (queue full) %" PRIu32 " (refused) %" PRIu32
                     " (not sent), CAT %" PRIu32 " in %" PRIu32 " out, log lines %" PRIu32 ", events %" PRIu32,
                     losses.datagram_overflows, losses.datagram_refused, losses.send_errors, losses.cat_rx_overflows,
                     losses.cat_tx_drops, losses.log_drops, losses.event_drops);
        }
        const ReceiveStats heard = client.online ? client.connection.received() : ReceiveStats{};
        client.usb.report({.speaker_underruns = client.codec.speaker_underruns(),
                           .mic_overruns = client.codec.mic_overruns(),
                           .received = heard});
        if (const auto hook = report_hook.load()) {
            hook({.speaker_underruns = client.codec.speaker_underruns(),
                  .mic_overruns = client.codec.mic_overruns(),
                  .frames = heard.frames,
                  .lost = heard.lost,
                  .late = heard.late,
                  .overflow = heard.overflow,
                  .underrun = heard.underrun,
                  .gap_filled = heard.gap_filled,
                  .queue_min = heard.queue_min,
                  .queue_max = heard.queue_max});
        }
        client.probe.report({.dropped_ticks = dropped,
                             .key_events = client.engine.key_events(),
                             .speaker_underruns = client.codec.speaker_underruns(),
                             .mic_overruns = client.codec.mic_overruns(),
                             .engine_wakes = client.engine.wakes(),
                             .engine = client.engine.task(),
                             .audio = client.audio.task()});
    }
}

// What the settings store does not hold
Connection::Config board_config() {
    Connection::Config config;
    ClientSettings &base = config.base;
    // The radio unit is told the MAC address; zeros do if it cannot be read
    (void)esp_wifi_get_mac(WIFI_IF_STA, base.mac.data());
    base.cat_baud = CONFIG_RRC_CAT_BAUD;
    base.transmit = kTransmit;
    base.full_duplex = kTransmitTest;  // The test's operator listens to the radio's monitor, whatever is stored
    config.cat = {.uart = CONFIG_RRC_CAT_UART,
                  .tx_pin = CONFIG_RRC_CAT_TX_PIN,
                  .rx_pin = CONFIG_RRC_CAT_RX_PIN,
                  .baud = CONFIG_RRC_CAT_BAUD};
    return config;
}

// A failure leaves the local keying
void start_connection(Client &client) {
    const Connection::Config config = board_config();
    const esp_err_t ret = client.connection.start(config, client.engine.keyer(), client.engine.task());
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "No connection to a radio unit: %s", esp_err_to_name(ret));
        return;
    }
    client.online = true;
    ESP_LOGI(TAG, "CAT on UART%d, TX GPIO%d, RX GPIO%d, %d baud. %s", config.cat.uart, config.cat.tx_pin,
             config.cat.rx_pin, config.cat.baud, kTransmit ? "TRANSMITTING IS ON" : "Receive only");
    if (kTransmit) {
        ESP_LOGI(TAG, "PTT on GPIO%d, released after %u s", kPttPin,
                 static_cast<unsigned>(client.settings.common().tx_limit_s));
    }
    const CommonSettings common = client.settings.common();
    const Profile profile = client.settings.read_profile(common.selected_profile);
    if (profile.empty()) {
        ESP_LOGW(TAG, "Profile %u has no host: local keying only until one is set", common.selected_profile + 1u);
    } else {
        ESP_LOGI(TAG, "Radio unit %s, profile %u", profile.host.data(), common.selected_profile + 1u);
    }
}

esp_err_t start(Client &client, i2c_master_bus_handle_t i2c_bus) {
    // An option that does not fit is left out of profile 1, and would be missed without a word
    if (std::strlen(CONFIG_RRC_HOST) > kHostMax || std::strlen(CONFIG_RRC_USER) > kUserMax ||
        std::strlen(CONFIG_RRC_PASSWORD) > kPasswordMax) {
        ESP_LOGE(TAG, "Options too long: address and user take %u characters at most, the password %u",
                 static_cast<unsigned>(kHostMax), static_cast<unsigned>(kPasswordMax));
    }
    client.settings.load();
    ESP_RETURN_ON_ERROR(client.codec.open(i2c_bus, client.settings.common().mic_gain_db), TAG, "Codec");
    client.settings.start(client.codec);
    client.usb.start();  // Without it the client runs all the same
    ESP_RETURN_ON_FALSE(client.sidetone.init(), ESP_ERR_NO_MEM, TAG, "No memory for the sidetone");
    ESP_RETURN_ON_ERROR(client.probe.start(), TAG, "Keying test");

    ESP_RETURN_ON_ERROR(client.engine.start(), TAG, "Engine");
    client.settings.attach(client.engine.task());
    client.ready = true;
    start_connection(client);
    Connection *connection = client.online ? &client.connection : nullptr;
    client.engine.run_with(connection);
    client.audio.start(connection);
    // Its stack is in PSRAM: it only reads counts and writes the log
    auto *report_stack = static_cast<StackType_t *>(heap_caps_malloc(kReportStackBytes, MALLOC_CAP_SPIRAM));
    if (report_stack != nullptr) {
        xTaskCreateStaticPinnedToCore(report_task, "rrc_report", kReportStackBytes, &client, kReportPriority,
                                      report_stack, &client.report_task_memory, kCore);
    } else {
        ESP_LOGE(TAG, "No memory for the reports");
    }
    keying_self_test_start(client.engine);
    load_test_start();
    if (connection != nullptr) {
        call_test_start({.connection = client.connection,
                         .engine = client.engine,
                         .codec = client.codec,
                         .audio = client.audio.task()});
        transmit_test_start({.connection = client.connection, .microphone = client.audio.microphone_level()});
        cw_test_start({.connection = client.connection, .engine = client.engine});
        if (client.settings.common().connect_at_start && client.settings.profile_set()) {
            (void)client.connection.request(Connection::Request::kConnect);  // The queue is empty
        }
    }
    const KeyerSettings keying = keyer_settings(client.settings.common(), client.settings.cw());
    ESP_LOGI(TAG, "Local keying: %d wpm, %u Hz. Dot GPIO%d, dash GPIO%d, straight key GPIO%d. KEY jack: %s",
             keying.speed_wpm, static_cast<unsigned>(keying.sidetone_hz), kDotPin, kDashPin, kStraightKeyPin,
             keying.straight_key ? "straight key on dot, dash ignored" : "paddle");
    return ESP_OK;
}

esp_err_t request(Connection::Request what) {
    Client &client = instance();
    if (!client.online) {
        return ESP_ERR_INVALID_STATE;
    }
    return client.connection.request(what) ? ESP_OK : ESP_ERR_NO_MEM;
}

// The settings, once they are read
SettingsStore *settings_store() {
    Client &client = instance();
    return client.ready ? &client.settings : nullptr;
}

}  // namespace
}  // namespace rrc

esp_err_t rrc_client_start(i2c_master_bus_handle_t i2c_bus) {
    rrc::Client &client = rrc::instance();
    if (client.started) {
        return ESP_ERR_INVALID_STATE;
    }
    client.started = true;  // Also after a failure: parts of it may be running
    return rrc::start(client, i2c_bus);
}

esp_err_t rrc_client_connect() {
    const rrc::SettingsStore *store = rrc::settings_store();
    if (store == nullptr || !store->profile_set()) {
        return ESP_ERR_INVALID_STATE;
    }
    return rrc::request(rrc::Connection::Request::kConnect);
}

esp_err_t rrc_client_disconnect() {
    return rrc::request(rrc::Connection::Request::kDisconnect);
}

rrc::ConnectionStatus rrc_client_status() {
    return rrc::instance().connection.status();
}

std::optional<uint16_t> rrc_client_audio_loss() {
    return rrc::instance().connection.audio_loss();
}

esp_err_t rrc_client_set_listen_filter(uint16_t low_hz, uint16_t high_hz) {
    return rrc::instance().listen.set(low_hz, high_hz) ? ESP_OK : ESP_ERR_INVALID_ARG;
}

void rrc_client_listen_filter_off() {
    rrc::instance().listen.off();
}

void rrc_client_set_listen_outputs(bool speaker, bool pc) {
    rrc::instance().listen.set_outputs(speaker, pc);
}

esp_err_t rrc_client_sound_open(rrc::SoundSource source) {
    rrc::SoundTap &tap = rrc::instance().sound;
    if (!tap.has_storage()) {
        auto *samples = static_cast<int16_t *>(heap_caps_malloc(rrc::SoundTap::kSamples * sizeof(int16_t),
                                                                MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
        if (samples == nullptr) {
            return ESP_ERR_NO_MEM;
        }
        tap.set_storage(samples);
    }
    tap.open(source);
    return ESP_OK;
}

void rrc_client_sound_close() {
    rrc::instance().sound.close();
}

void rrc_client_sound_rest() {
    rrc::instance().sound.rest();
}

size_t rrc_client_sound_read(int16_t *samples, size_t max) {
    return rrc::instance().sound.read(samples, max);
}

uint32_t rrc_client_sound_dropped() {
    return rrc::instance().sound.dropped();
}

void rrc_client_set_report_hook(void (*hook)(const rrc::AudioCounters &)) {
    rrc::report_hook = hook;
}

esp_err_t rrc_client_read_settings(rrc::CommonSettings *settings) {
    const rrc::SettingsStore *store = rrc::settings_store();
    if (store == nullptr) {
        return ESP_ERR_INVALID_STATE;
    }
    if (settings == nullptr) {
        return ESP_ERR_INVALID_ARG;
    }
    *settings = store->common();
    return ESP_OK;
}

esp_err_t rrc_client_set(rrc::Setting setting, int value) {
    rrc::SettingsStore *store = rrc::settings_store();
    return store != nullptr ? store->set(setting, value) : ESP_ERR_INVALID_STATE;
}

esp_err_t rrc_client_read_profile(size_t index, rrc::Profile *profile) {
    const rrc::SettingsStore *store = rrc::settings_store();
    if (store == nullptr) {
        return ESP_ERR_INVALID_STATE;
    }
    if (index >= rrc::kProfiles || profile == nullptr) {
        return ESP_ERR_INVALID_ARG;
    }
    *profile = store->read_profile(index);
    return ESP_OK;
}

esp_err_t rrc_client_write_profile(size_t index, const rrc::ProfileUpdate &update) {
    rrc::SettingsStore *store = rrc::settings_store();
    return store != nullptr ? store->write_profile(index, update) : ESP_ERR_INVALID_STATE;
}

esp_err_t rrc_client_select_profile(size_t index) {
    rrc::SettingsStore *store = rrc::settings_store();
    return store != nullptr ? store->select_profile(index) : ESP_ERR_INVALID_STATE;
}

esp_err_t rrc_client_set_cw(uint8_t speed_wpm, uint16_t pitch_hz) {
    rrc::SettingsStore *store = rrc::settings_store();
    return store != nullptr ? store->set_cw(speed_wpm, pitch_hz) : ESP_ERR_INVALID_STATE;
}
