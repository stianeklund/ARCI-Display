#include "radio_link.h"

#include <array>
#include <cstring>
#include <new>
#include <string_view>

#include "byte_ring.h"
#include "call.h"
#include "mute_memory.h"
#include "voice.h"

extern "C" {
#include "radio/radio_modes.h"
}

namespace rrc {
namespace {

constexpr uint8_t kMode = 20;
constexpr uint8_t kBoardRevision = 8;
constexpr uint16_t kAntennaSwitchPort = 13010;  // Not used by a control unit
constexpr uint16_t kCharTimeoutMs = 3;
constexpr size_t kInputSize = 256;
constexpr size_t kOutputSize = 256;
constexpr std::string_view kPowerQuery = "PS;";
constexpr std::string_view kPowerOn = "PS1;";
constexpr std::string_view kPowerOff = "PS0;";
constexpr std::string_view kMute = "RRM1;";

std::span<const uint8_t> bytes_of(std::string_view text) {
    return {reinterpret_cast<const uint8_t *>(text.data()), text.size()};
}

}  // namespace

struct RadioLink::State {
    Network *network;
    CatOutput *display;
    Call *call;
    Voice *voice;
    ClientListener *listener;

    radio_modes radio;
    ByteRing<kInputSize> input;
    std::array<uint8_t, kOutputSize> output;
    size_t output_length;

    bool network_up;
    bool mute_on_transmit;
    bool ptt;
    bool connect_wanted;
    bool power_pending;  // PS1; or PS0; of set_connect_wanted() is still to be queued
    bool answer_pending;  // The unit asked PS;
    bool polling;         // Inside the mode's poll: what it writes to the CAT port now is its own
    bool was_off;
    bool switched_off;
    MuteMemory mute;
    bool mute_pending;  // RRM1; is still to be queued

    static State &of(void *context) { return *static_cast<State *>(context); }

    bool at_message_boundary() const {
        return input.empty() && radio.m.d.rx_count == 0 && !radio.m.d.rrm_discard;
    }

    void to_display(std::span<const uint8_t> data) {
        mute.from_unit(data);
        display->write(data);
    }

    void flush_output() {
        if (output_length != 0) {
            to_display({output.data(), output_length});
            output_length = 0;
        }
    }

    // radioctrl_hal
    static bool link_up(void *context) { return of(context).network_up; }
    static uint8_t call_state(void *context) { return static_cast<uint8_t>(of(context).call->state()); }
    static bool udp_open(void *context, radioctrl_sock socket, uint16_t local_port) {
        // The antenna switch belongs to the radio unit
        return socket == RC_SOCK_RADIO && of(context).network->open(SocketKind::kRadio, local_port, 0);
    }
    static bool udp_send(void *context, radioctrl_sock socket, const uint8_t ip[4], uint16_t port,
                         const uint8_t *data, size_t len) {
        if (socket == RC_SOCK_RADIO) {
            // False makes OpenRRC ask for a restart. A send that fails here, with the network gone, is no reason for that
            (void)of(context).network->send(SocketKind::kRadio, Ipv4{ip[0], ip[1], ip[2], ip[3]}, port, {data, len});
        }
        return true;
    }
    static void gpio_write(void *, radioctrl_pin, bool) {}
    static bool gpio_read(void *context, radioctrl_pin pin) { return pin == RC_PIN_SENSE_P325 && of(context).ptt; }
    static void com_write(void *, radioctrl_com, const uint8_t *, size_t) {}
    static void tx_begin(void *context) { of(context).output_length = 0; }
    static void tx_byte(void *context, uint8_t byte) {
        State &state = of(context);
        if (state.output_length == state.output.size()) {
            state.flush_output();
        }
        state.output[state.output_length++] = byte;
    }
    static void tx_end(void *context) { of(context).flush_output(); }
    static void keyer_ascii(void *, const uint8_t *, size_t) {}
    static void keyer_event(void *, const uint8_t[8], bool) {}
    static void fsk_push(void *, uint8_t) {}
    static void mute_sequence(void *context, const uint8_t *data, size_t len) {
        radio_modes_mute_sequence(&of(context).radio, data, len);
    }
    // Mode 20 mutes while we transmit
    static void speaker_mute(void *context, bool mute) {
        State &state = of(context);
        state.voice->speaker_mute(mute && state.mute_on_transmit);
    }
    static void send_info(void *context, const char *text) { of(context).call->command(SIP_CMD_INFO, text); }
    static void disconnect(void *context) { of(context).call->hang_up(); }
    static void resolve_name(void *, const char *) {}  // The session resolves
    static bool resolve_result(void *context, uint8_t ip[4]) {
        const Call &call = *of(context).call;
        if (!call.address_known()) {
            return false;
        }
        std::memcpy(ip, call.peer_address().data(), call.peer_address().size());
        return true;
    }
    static void request_reset(void *context, uint32_t, uint8_t) {
        of(context).listener->log("radio: OpenRRC asked for a restart, ignored");
    }
    static void ptt_set(void *context, bool on, bool from_keyer) {
        radio_modes_ptt(&of(context).radio, on, from_keyer);
    }
    static bool mute_sequence_take(void *, const uint8_t **, size_t *) { return false; }
    static void unused(void *) {}
    static void status_led(void *, uint16_t) {}
    static void log(void *context, uint8_t, const char *text) { of(context).listener->log(text); }

    // radio_modes_hal
    static int com0_read(void *context) { return of(context).input.pop(); }
    static bool system_ready(void *) { return true; }
    static int sip_command(void *context, int command, const char *argument) {
        Call &call = *of(context).call;
        call.command(command, argument);
        return static_cast<int>(call.state());
    }
    static void set_call_state(void *context, int state) { of(context).call->set_state(state); }
    // The program mode wants the coding of its own "Audio quality" setting. The radio unit chooses: Voice follows it
    static void audio_set_coding(void *, int) {}
    static void led_set(void *, unsigned, uint16_t) {}
    static bool pin_read(void *, radio_modes_pin pin) { return pin == RADIO_MODES_PIN_IN0; }  // High is open
    static void pin_write(void *, radio_modes_pin, bool) {}
    static void txd_enable(void *, bool) {}
    static bool ptt_input(void *context) { return of(context).ptt; }
    static bool no(void *) { return false; }
    static void flush_rx(void *context) { of(context).input.clear(); }
    static void pulse_play(void *, const uint8_t *, size_t, uint8_t) {}
    static void pulse_ptt(void *, bool) {}
    static void keyer_speed(void *, uint8_t) {}
    static void cat_message(void *context, const uint8_t *data, size_t len) {
        State &state = of(context);
        const std::string_view message{reinterpret_cast<const char *>(data), len};
        // The unit's own poll. A reply of the radio is longer, and comes from the network, not out of the poll
        if (state.polling && message == kPowerQuery) {
            state.answer_pending = state.connect_wanted;
            return;
        }
        state.to_display({data, len});
    }
};

RadioLink::RadioLink() = default;
RadioLink::~RadioLink() = default;

bool RadioLink::init(const ClientSettings &settings, Network &network, CatOutput &display, Call &call, Voice &voice,
                     ClientListener &listener) {
    std::unique_ptr<State> fresh(new (std::nothrow) State{});
    if (!fresh) {
        return false;  // What was set up before stays
    }
    State &state = *fresh;
    state.network = &network;
    state.display = &display;
    state.call = &call;
    state.voice = &voice;
    state.listener = &listener;
    state.mute_on_transmit = settings.mute_on_transmit;

    radioctrl_config config = {};
    config.control_panel = true;
    config.mode = kMode;
    config.cmd_port = settings.data_port;
    config.antenna_switch_port = kAntennaSwitchPort;
    config.ptt_delay_ms = static_cast<uint16_t>(settings.packet_ms * settings.jitter_start);
    config.board_rev = kBoardRevision;
    static_assert(sizeof config.sip_contact == sizeof settings.host);
    std::memcpy(config.sip_contact, settings.host.data(), sizeof config.sip_contact);

    radioctrl_hal control = {};
    control.ctx = &state;
    control.network_up = State::link_up;
    control.call_state = State::call_state;
    control.udp_open = State::udp_open;
    control.udp_send = State::udp_send;
    control.gpio_write = State::gpio_write;
    control.gpio_read = State::gpio_read;
    control.com_write = State::com_write;
    control.radio_tx_begin = State::tx_begin;
    control.radio_tx_byte = State::tx_byte;
    control.radio_tx_end = State::tx_end;
    control.keyer_ascii = State::keyer_ascii;
    control.keyer_timed_event = State::keyer_event;
    control.fsk_push = State::fsk_push;
    control.mute_sequence = State::mute_sequence;
    control.speaker_mute = State::speaker_mute;
    control.sip_send_info = State::send_info;
    control.sip_disconnect = State::disconnect;
    control.resolve_name = State::resolve_name;
    control.resolve_result = State::resolve_result;
    control.request_reset = State::request_reset;
    control.ptt_set = State::ptt_set;
    control.mute_sequence_take = State::mute_sequence_take;
    control.send_ext_inputs = State::unused;
    control.reset_ext_inputs = State::unused;
    control.queue_ext_inputs = State::unused;
    control.mute_sequence_clear = State::unused;
    control.configure_outputs = State::unused;
    control.status_led = State::status_led;
    control.log = State::log;

    radio_modes_hal modes = {};
    modes.ctx = &state;
    modes.com0_read = State::com0_read;
    modes.system_ready = State::system_ready;
    modes.sip_command = State::sip_command;
    modes.set_call_state = State::set_call_state;
    modes.audio_set_coding = State::audio_set_coding;
    modes.led_set = State::led_set;
    modes.pin_read = State::pin_read;
    modes.pin_write = State::pin_write;
    modes.com0_txd_enable = State::txd_enable;
    modes.ptt_input = State::ptt_input;
    modes.fsk_active = State::no;
    modes.usb_ptt = State::no;
    modes.com0_flush_rx = State::flush_rx;
    modes.pulse_play = State::pulse_play;
    modes.pulse_ptt_frame = State::pulse_ptt;
    modes.pulse_capture_init = State::unused;
    modes.tone_playing = State::no;
    modes.tone_stop = State::unused;
    modes.keyer_speed_set = State::keyer_speed;
    modes.com0_message = State::cat_message;

    radio_modes_settings modes_settings = {};
    modes_settings.com0_baud = settings.cat_baud;
    modes_settings.com2_baud = settings.cat_baud;
    modes_settings.char_timeout_ms = kCharTimeoutMs;

    radio_modes_init(&state.radio, &config, &control, &modes, &modes_settings);
    state.radio.env.call_inhibit = true;
    radio_modes_select(&state.radio);
    state_ = std::move(fresh);
    return true;
}

size_t RadioLink::cat_push(std::span<const uint8_t> data) {
    const size_t taken = state_->input.push(data);
    state_->mute.from_display(data.first(taken));
    return taken;
}

void RadioLink::poll() {
    State &state = *state_;
    radioctrl &rc = state.radio.rc;
    for (;;) {
        // The poll takes one message each time. Ours go in between whole messages of the display
        if (state.at_message_boundary()) {
            if (state.power_pending) {
                state.power_pending = false;
                state.answer_pending = false;
                state.input.push(bytes_of(state.connect_wanted ? kPowerOn : kPowerOff));
            } else if (state.answer_pending) {
                state.answer_pending = false;
                state.input.push(bytes_of(kPowerOn));
            } else if (state.mute_pending) {
                state.mute_pending = false;
                state.input.push(bytes_of(kMute));
            }
        }
        state.polling = true;
        if (rc.mode.poll != nullptr) {
            rc.mode.poll(&rc);
        }
        state.polling = false;

        const bool off = state.radio.m.d.ctrl_off;
        if (off && !state.was_off && state.connect_wanted) {
            state.switched_off = true;
        }
        state.was_off = off;

        const bool own_waiting = state.power_pending || state.answer_pending || state.mute_pending;
        if (state.input.empty() && !(own_waiting && state.at_message_boundary())) {
            break;
        }
    }
}

void RadioLink::set_connect_wanted(bool wanted) {
    state_->connect_wanted = wanted;
    state_->power_pending = true;
    state_->switched_off = false;
}

void RadioLink::restore_mute() {
    state_->mute.restore();
    state_->mute_pending = state_->mute.ask_again();
}

void RadioLink::forget_mute() {
    state_->mute.forget();
    state_->mute_pending = false;
}

bool RadioLink::take_switched_off() {
    const bool off = state_->switched_off;
    state_->switched_off = false;
    return off;
}

void RadioLink::set_ptt(bool closed) {
    state_->ptt = closed;
}

void RadioLink::report_ptt() {
    radio_modes_eight_volt_report(&state_->radio, static_cast<int>(state_->call->state()));
}

uint8_t RadioLink::ptt_flag() const {
    return state_->radio.rc.mute_flag;
}

void RadioLink::set_network_up(bool up) {
    state_->network_up = up;
}

void RadioLink::set_env(bool call_inhibit, uint16_t ptt_delay_ms) {
    state_->radio.env.call_inhibit = call_inhibit;
    state_->radio.rc.cfg.ptt_delay_ms = ptt_delay_ms;
}

void RadioLink::tick_1ms() {
    radio_modes_tick_1ms(&state_->radio);
}

void RadioLink::tick_10ms() {
    radioctrl_tick_10ms(&state_->radio.rc);
}

void RadioLink::periodic() {
    radioctrl &rc = state_->radio.rc;
    if (rc.mode.periodic != nullptr) {
        rc.mode.periodic(&rc);
    }
}

void RadioLink::tick_1s() {
    if (state_->mute.ask_again()) {
        state_->mute_pending = true;
    }
    radioctrl_tick_1s(&state_->radio.rc);
}

void RadioLink::open() {
    radioctrl_open(&state_->radio.rc);
}

void RadioLink::update_outputs() {
    radioctrl_update_outputs(&state_->radio.rc);
}

void RadioLink::udp_receive(const Ipv4 &source, uint16_t source_port, std::span<const uint8_t> data) {
    radio_modes_udp_rx(&state_->radio, data.data(), data.size(), source.data(), source_port);
}

void RadioLink::send_key_event(const KeyEventWire &wire) {
    radioctrl_send_timed(&state_->radio.rc, wire.data());
}

void RadioLink::set_peer(const Ipv4 &address) {
    radioctrl_set_peer(&state_->radio.rc, address.data());
}

void RadioLink::set_data_port(uint16_t port) {
    radioctrl_set_tx_port(&state_->radio.rc, port);
}

void RadioLink::sip_data(const char *body) {
    radioctrl &rc = state_->radio.rc;
    if (rc.mode.sip_data != nullptr) {
        rc.mode.sip_data(&rc, body);
    }
}

void RadioLink::peer_announce(bool nano, uint8_t peer_mode) {
    radio_modes_peer_announce(&state_->radio, nano, peer_mode);
}

void RadioLink::call_ended() {
    radio_modes_call_ended(&state_->radio);
}

void RadioLink::note_sip_error() {
    radio_modes_note_sip_error(&state_->radio);
}

}  // namespace rrc
