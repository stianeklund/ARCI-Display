#include "connection.h"

#include "contact_debounce.h"
#include "engine_events.h"
#include "esp_check.h"
#include "esp_log.h"
#include "key_inputs.h"

namespace rrc {
namespace {

constexpr const char *TAG = "RRC_LINK";

uint32_t now_ms() {
    return static_cast<uint32_t>(esp_timer_get_time() / 1000);
}

NetworkPort::Ports ports_of(const ClientSettings &settings) {
    return {.sip = settings.sip_port, .audio = settings.audio_port, .data = settings.data_port};
}

}  // namespace

esp_err_t Connection::start(const Config &config, Keyer &keyer, TaskHandle_t engine) {
    engine_ = engine;
    base_ = config.base;
    transmit_ = base_.transmit;
    ClientSettings settings = base_;
    (void)settings_.fill(settings);  // Without a host there is no radio unit yet
    requests_ = xQueueCreateStatic(kRequests, sizeof(Request), requests_bytes_.data(), &requests_memory_);

    esp_timer_create_args_t timer = {};
    timer.callback = on_protocol_timer;
    timer.arg = this;
    timer.name = "rrc_protocol";
    timer.skip_unhandled_events = true;  // The session counts the time itself
    ESP_RETURN_ON_ERROR(esp_timer_create(&timer, &timer_), TAG, "Protocol timer");

    ESP_RETURN_ON_ERROR(relay_.start(), TAG, "Status");
    const bool ok = session_.init(settings, {.network = network_,
                                                    .display = *this,
                                                    .audio_lock = audio_lock_,
                                                    .tones = sidetone_,
                                                    .listen = listen_,
                                                    .listener = relay_,
                                                    .keyer = keyer});
    ESP_RETURN_ON_FALSE(ok, ESP_ERR_INVALID_STATE, TAG, "The client does not take these settings");

    ESP_RETURN_ON_ERROR(network_.start(ports_of(settings), engine), TAG, "Network");
    ESP_RETURN_ON_ERROR(cat_.start(config.cat, engine), TAG, "CAT port");
    ESP_RETURN_ON_ERROR(wifi_.start(engine), TAG, "WiFi events");
    return ESP_OK;
}

void Connection::allow_transmit() {
    session_.allow_transmit();
    if (transmit_) {
        // The pin is set up with the key pins (KeyInputs::init)
        const esp_err_t ret = ptt_.init({.pin = kPttPin,
                                         .task = engine_,
                                         .wake_bits = engine_event::kPtt,
                                         .hold_ms = ContactDebounce::kHoldMs});
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "No PTT input: %s", esp_err_to_name(ret));
        }
    }
}

// One thing at a time, so that the engine can look at the keyer in between
uint32_t Connection::step(uint32_t pending) {
    const uint32_t now = now_ms();
    const auto take = [&pending](uint32_t bit) {
        const bool set = (pending & bit) != 0;
        pending &= ~bit;
        return set;
    };

    if (take(engine_event::kWifi)) {
        apply_wifi(now);
    } else if (take(engine_event::kRequest)) {
        if (take_request(now)) {
            pending |= engine_event::kRequest;  // There may be more
        }
    } else if (take(engine_event::kPtt)) {
        const bool closed = ptt_.update();
        if (transmit_) {
            session_.ptt_contact(closed, now);
        }
    } else if (take(engine_event::kAudio)) {
        session_.audio_ready(now);
    } else if (take(engine_event::kProtocolTimer)) {
        session_.timer(now);
        publish_received();
    } else if (take(engine_event::kResolved)) {
        if (const auto answer = network_.resolver().take()) {
            session_.name_resolved(answer->host.data(), answer->found ? &answer->address : nullptr, now);
        }
    } else if (take(engine_event::kDatagram)) {
        if (take_datagram(now)) {
            pending |= engine_event::kDatagram;
        }
    } else if (take(engine_event::kCat)) {
        pending = take_cat(pending, now);
    } else if (take(engine_event::kAsk)) {
        ask(now);
    } else if (take(engine_event::kStats)) {
        give_snapshot(now);
    } else {
        return 0;
    }
    set_protocol_timer(session_.needs_timer());
    return pending;
}

void Connection::apply_wifi(uint32_t now) {
    const WifiWatch::State wifi = wifi_.read();
    // Also a loss that is over already ends the call: its socket routes and perhaps the address are new
    if (network_up_ && (!wifi.up || wifi.downs != downs_ || wifi.address != own_address_)) {
        network_up_ = false;
        session_.network_down(now);
    }
    downs_ = wifi.downs;
    if (wifi.up && !network_up_) {
        network_up_ = true;
        own_address_ = wifi.address;
        session_.network_up(wifi.address, now);
    }
}

bool Connection::take_request(uint32_t now) {
    Request request;
    if (xQueueReceive(requests_, &request, 0) != pdTRUE) {
        return false;
    }
    if (request == Request::kConnect) {
        connect(now);
        settings_.connect_done();
    } else {
        session_.disconnect(now);
    }
    return true;
}

// While idle the profile and its settings may have changed since the last call
void Connection::connect(uint32_t now) {
    ClientSettings settings = base_;
    if (!settings_.fill(settings)) {
        relay_.log("no host in the selected profile: nothing to call");
        return;
    }
    settings.full_duplex = settings.full_duplex || base_.full_duplex;
    if (session_.configurable() &&
        !(network_.rebind(ports_of(settings)) && session_.configure(settings, now))) {
        relay_.log("the selected profile cannot be used");
        return;
    }
    session_.connect(now);
}

void Connection::apply(const CommonSettings &settings) {
    const uint32_t now = now_ms();
    session_.set_speaker_volume(settings.speaker_volume);
    session_.set_pc_volume(settings.pc_volume);
    session_.set_speaker_mute(settings.full_duplex || base_.full_duplex, settings.ptt_off_mute_ms);
    session_.set_call_options(settings.tx_limit_s, jitter_packets(settings.jitter_ms, base_.packet_ms), now);
    set_protocol_timer(session_.needs_timer());
}

bool Connection::take_datagram(uint32_t now) {
    NetworkPort::Datagram datagram;
    if (!network_.take(datagram)) {
        return false;
    }
    session_.datagram(datagram.kind, datagram.source, datagram.source_port, datagram.data, now);
    network_.give_back(datagram);
    return true;
}

uint32_t Connection::take_cat(uint32_t pending, uint32_t now) {
    CatPort::Chunk chunk;
    if (!cat_.take(chunk)) {
        return pending;
    }
    serial_mid_command_ = chunk.data.back() != ';';
    session_.cat_input(chunk.data, now);
    cat_.give_back(chunk);
    pending |= engine_event::kCat;
    if (question_waits_ && !serial_mid_command_) {
        question_waits_ = false;
        pending |= engine_event::kAsk;
    }
    return pending;
}

// Between whole commands of the serial port
void Connection::ask(uint32_t now) {
    if (serial_mid_command_) {
        question_waits_ = true;
        return;
    }
    const std::string_view question = probe_.ask();
    session_.cat_input({reinterpret_cast<const uint8_t *>(question.data()), question.size()}, now);
}

void Connection::write(std::span<const uint8_t> data) {
    cat_.write(data);
    probe_.answer(data);
}

void Connection::give_snapshot(uint32_t now) {
    const TaskHandle_t task = snapshot_for_.exchange(nullptr);
    if (task == nullptr) {
        return;
    }
    snapshot_ = {.received = session_.take_receive_stats(),
                 .cat = probe_.counts(),
                 .ptt = session_.ptt(),
                 .ptt_on_ms = session_.ptt_on_ms(now),
                 .frames_sent = session_.frames_sent()};
    xTaskNotifyGive(task);
}

void Connection::set_protocol_timer(bool on) {
    if (on == timer_on_) {
        return;
    }
    timer_on_ = on;
    if (on) {
        ESP_ERROR_CHECK_WITHOUT_ABORT(esp_timer_start_periodic(timer_, Session::kTimerMs * 1000));
    } else {
        ESP_ERROR_CHECK_WITHOUT_ABORT(esp_timer_stop(timer_));
    }
}

void Connection::on_protocol_timer(void *connection) {
    notify_engine(static_cast<Connection *>(connection)->engine_, engine_event::kProtocolTimer);
}

// Without transmit the keyer only makes the sidetone
bool Connection::key_event(bool down, const KeyEventWire &wire) {
    return transmit_ && session_.key_event(down, wire, now_ms());
}

void Connection::publish_received() {
    const ReceiveStats counts = session_.receive_counts();
    frames_ = counts.frames;
    lost_ = counts.lost;
    late_ = counts.late;
    overflow_ = counts.overflow;
    underrun_ = counts.underrun;
    gap_filled_ = counts.gap_filled;
    queue_min_ = counts.queue_min;
    queue_max_ = counts.queue_max;
    const bool in_call = session_.state() == ClientState::kInCall;
    const std::optional<uint16_t> loss = loss_window_.update(counts, in_call, now_ms());
    audio_loss_ = loss ? *loss : -1;
}

void Connection::audio_block(std::span<const int16_t> microphone, std::span<int16_t> speaker,
                             std::span<int16_t> radio, std::span<int16_t> pc) {
    const std::span<const int16_t> to_radio = transmit_ ? microphone : std::span<const int16_t>(silence_);
    if (session_.audio_block(to_radio, speaker, radio, pc)) {
        notify_engine(engine_, engine_event::kAudio);
    }
}

bool Connection::request(Request request) {
    // From here until the engine has acted on it no other profile can be selected or edited
    if (request == Request::kConnect) {
        settings_.connect_requested();
    }
    if (xQueueSend(requests_, &request, 0) != pdTRUE) {
        if (request == Request::kConnect) {
            settings_.connect_done();
        }
        return false;
    }
    notify_engine(engine_, engine_event::kRequest);
    return true;
}

Connection::Losses Connection::losses() const {
    return {.datagram_overflows = network_.overflows(),
            .datagram_refused = network_.refused(),
            .send_errors = network_.send_errors(),
            .cat_rx_overflows = cat_.rx_overflows(),
            .cat_tx_drops = cat_.tx_drops(),
            .log_drops = relay_.log_drops(),
            .event_drops = relay_.event_drops()};
}

void Connection::ask_cat() {
    notify_engine(engine_, engine_event::kAsk);
}

bool Connection::snapshot(Snapshot &out, TickType_t wait) {
    ulTaskNotifyTake(pdTRUE, 0);  // An answer that came too late for the last call
    snapshot_for_.store(xTaskGetCurrentTaskHandle());
    notify_engine(engine_, engine_event::kStats);
    if (ulTaskNotifyTake(pdTRUE, wait) == 0) {
        return false;
    }
    out = snapshot_;
    return true;
}

}  // namespace rrc
