#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <span>

#include "audio_lock.h"
#include "board_audio_format.h"
#include "cat_port.h"
#include "cat_probe.h"
#include "client_ports.h"
#include "client_settings.h"
#include "contact_input.h"
#include "esp_err.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "keyer.h"
#include "listen_filter.h"
#include "loss_window.h"
#include "network_port.h"
#include "session.h"
#include "settings_store.h"
#include "sidetone.h"
#include "status_relay.h"
#include "wifi_watch.h"

namespace rrc {

// The client core with the board around it: network, serial port, PTT contact and audio. The engine task is the only
// user of the Session; the other tasks hand it what they have and wake it.
class Connection final : private CatOutput {
public:
    struct Config {
        // What the settings store does not hold. Profile, time limit and jitter buffer come from the store
        ClientSettings base;
        CatPort::Config cat;
    };

    enum class Request : uint8_t { kConnect, kDisconnect };

    // For the call test and the transmit test
    struct Snapshot {
        ReceiveStats received;
        CatProbe::Counts cat;
        PttState ptt;
        uint32_t ptt_on_ms = 0;
        uint32_t frames_sent = 0;  // Audio frames to the radio unit, since the start
    };

    // What did not fit or did not get out, since the start
    struct Losses {
        uint32_t datagram_overflows = 0;
        uint32_t datagram_refused = 0;
        uint32_t send_errors = 0;
        uint32_t cat_rx_overflows = 0;
        uint32_t cat_tx_drops = 0;
        uint32_t log_drops = 0;
        uint32_t event_drops = 0;

        bool operator==(const Losses &) const = default;
    };

    struct Tasks {
        TaskHandle_t receive = nullptr;
        TaskHandle_t cat = nullptr;
        TaskHandle_t log = nullptr;
    };

    Connection(Sidetone &sidetone, SettingsStore &settings, ListenFilter &listen)
        : sidetone_(sidetone), settings_(settings), listen_(listen) {}
    Connection(const Connection &) = delete;
    Connection &operator=(const Connection &) = delete;

    // Before the engine uses the connection. `keyer` is set up, `engine` is the engine task
    esp_err_t start(const Config &config, Keyer &keyer, TaskHandle_t engine);

    // Engine task, once: the start check has passed. The PTT contact is followed from here on
    void allow_transmit();
    // Engine task: does one of the things that `pending` (engine_event bits) names, and returns what is left
    uint32_t step(uint32_t pending);
    bool key_event(bool down, const KeyEventWire &wire);  // True if it went to the radio link
    // Engine task: the settings that hold without a new call
    void apply(const CommonSettings &settings);

    // Audio task, a block of each
    void audio_block(std::span<const int16_t> microphone, std::span<int16_t> speaker, std::span<int16_t> radio,
                     std::span<int16_t> pc);
    // Whether the microphone given there goes to the radio unit
    bool sends_microphone() const { return transmit_ && session_.sends_microphone(); }

    // Any task, without waiting
    bool request(Request request);
    ConnectionStatus status() const { return relay_.read(); }
    Losses losses() const;
    // Of the received sound: the counts, as of the engine's last protocol timer
    ReceiveStats received() const {
        return {.frames = frames_.load(), .lost = lost_.load(), .late = late_.load(),
                .overflow = overflow_.load(), .underrun = underrun_.load(), .gap_filled = gap_filled_.load(),
                .queue_min = queue_min_.load(), .queue_max = queue_max_.load()};
    }
    // LossWindow of those, at the same times
    std::optional<uint16_t> audio_loss() const {
        const int32_t permille = audio_loss_.load();
        return permille < 0 ? std::nullopt : std::optional<uint16_t>(permille);
    }
    Tasks tasks() const { return {.receive = network_.task(), .cat = cat_.task(), .log = relay_.task()}; }

    // One task, a test: ask the next CAT question through the same path as the serial port, and get the counters from
    // the engine task
    void ask_cat();
    bool snapshot(Snapshot &out, TickType_t wait);

private:
    static constexpr size_t kRequests = 4;

    void write(std::span<const uint8_t> data) override;  // CAT to the display

    void apply_wifi(uint32_t now_ms);
    bool take_request(uint32_t now_ms);
    void connect(uint32_t now_ms);
    bool take_datagram(uint32_t now_ms);
    uint32_t take_cat(uint32_t pending, uint32_t now_ms);
    void ask(uint32_t now_ms);
    void give_snapshot(uint32_t now_ms);
    void publish_received();
    void set_protocol_timer(bool on);
    static void on_protocol_timer(void *connection);

    Sidetone &sidetone_;
    SettingsStore &settings_;
    ListenFilter &listen_;
    ClientSettings base_;
    bool transmit_ = false;
    TaskHandle_t engine_ = nullptr;

    RecursiveAudioLock audio_lock_;
    StatusRelay relay_{settings_};
    NetworkPort network_;
    CatPort cat_;
    WifiWatch wifi_;
    ContactInput ptt_;
    Session session_;
    CatProbe probe_;

    esp_timer_handle_t timer_ = nullptr;
    bool timer_on_ = false;
    bool network_up_ = false;  // As the session knows it
    Ipv4 own_address_{};
    uint32_t downs_ = 0;
    bool serial_mid_command_ = false;  // A question of the call test waits for the end of the command
    bool question_waits_ = false;

    QueueHandle_t requests_ = nullptr;
    StaticQueue_t requests_memory_{};
    std::array<uint8_t, kRequests * sizeof(Request)> requests_bytes_{};

    std::atomic<uint32_t> frames_{0};
    std::atomic<uint32_t> lost_{0};
    std::atomic<uint32_t> late_{0};
    std::atomic<uint32_t> overflow_{0};
    std::atomic<uint32_t> underrun_{0};
    std::atomic<uint32_t> gap_filled_{0};
    std::atomic<uint32_t> queue_min_{0};
    std::atomic<uint32_t> queue_max_{0};
    LossWindow loss_window_;              // Engine task
    std::atomic<int32_t> audio_loss_{-1};  // -1: not known
    std::atomic<TaskHandle_t> snapshot_for_{nullptr};
    Snapshot snapshot_;
    board_audio::Block silence_{};
};

}  // namespace rrc
