#include "call.h"

#include <array>
#include <cstdio>
#include <cstring>
#include <new>
#include <string_view>

#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#endif
#include "radio_link.h"
#include "voice.h"

// call_history.h of OpenRRC uses C's _Static_assert, which C++ does not know. The C library of ESP-IDF defines it for
// C++ in sys/cdefs.h, the one of the PC does not
#if __has_include(<sys/cdefs.h>)
#include <sys/cdefs.h>
#endif
#ifndef _Static_assert
#define _Static_assert static_assert
#endif
extern "C" {
#include "sip/sip_build.h"
#include "sip/sip_parse.h"
#include "sip/sip_transport.h"
#include "util/ipv4.h"
}

namespace rrc {
namespace {

static_assert(static_cast<int>(CallState::kIdle) == SIP_STATE_IDLE);
static_assert(static_cast<int>(CallState::kCalling) == SIP_STATE_CALLING);
static_assert(static_cast<int>(CallState::kInCall) == SIP_STATE_IN_CALL);
static_assert(static_cast<int>(CallState::kRinging) == SIP_STATE_RINGING);
static_assert(static_cast<int>(CallState::kRegistering) == SIP_STATE_REGISTERING);
static_assert(static_cast<int>(CallState::kError) == SIP_STATE_ERROR);

constexpr uint8_t kMode = 20;
constexpr uint8_t kMinPtimeMs = 20;
// The radio unit stores the password behind this marker, and both ends use the two together
constexpr std::string_view kSecretMarker = "x5atd";
constexpr std::string_view kResponse = "SIP/2.0 ";
constexpr std::string_view kInvite = "INVITE ";
// The Call-IDs of the probes start so. OpenRRC's calls have a number there
constexpr std::string_view kProbeId = "probe-";

int response_status(std::string_view text) {
    if (!text.starts_with(kResponse) || text.size() < kResponse.size() + 3) {
        return 0;
    }
    int status = 0;
    for (const char digit : text.substr(kResponse.size(), 3)) {
        if (digit < '0' || digit > '9') {
            return 0;
        }
        status = status * 10 + (digit - '0');
    }
    return status;
}

}  // namespace

struct Call::State {
#ifdef ESP_PLATFORM
    // Large, and only the engine task's: in PSRAM
    static void *operator new(size_t size, const std::nothrow_t &) noexcept {
        return heap_caps_malloc(size, MALLOC_CAP_SPIRAM);
    }
    static void operator delete(void *memory) noexcept { heap_caps_free(memory); }
#endif

    Network *network;
    Voice *voice;
    RadioLink *radio;
    ClientListener *listener;
    ClientSettings settings;

    sip_session sip;
    Ipv4 peer;
    bool peer_known;
    bool peer_fixed;  // The host is a dotted address
    int last_status;  // Of the latest response to the call

    bool probing;       // Probes of the present silence are out
    uint32_t silences;  // That were probed: each has its own Call-ID
    sip_counters probe_counters;
    sip_msg probe_message;  // The latest one sent
    sip_msg answer;         // Of the datagram that arrived, to see whether it answers a probe

    std::array<char, kSecretMarker.size() + ClientSettings::kPasswordMax + 1> secret;
    std::array<char, SIP_RX_MAX> tx;
    std::array<char, SIP_RX_MAX + 1> rx;

    static State &of(void *context) { return *static_cast<State *>(context); }

    void send_bytes(const sip_peer &to, const char *text, size_t length) {
        // UDP: a lost message is covered by the timers of the session
        (void)network->send(SocketKind::kSip, Ipv4{to.ip[0], to.ip[1], to.ip[2], to.ip[3]}, to.port,
                            {reinterpret_cast<const uint8_t *>(text), length});
    }

    static void send(void *context, const sip_peer *to, const sip_msg *msg) {
        State &state = of(context);
        const uint8_t *own = state.sip.cfg.id.ip;
        std::array<char, 16> realm;
        std::snprintf(realm.data(), realm.size(), "%u.%u.%u.%u", own[0], own[1], own[2], own[3]);

        sip_local local = {};
        std::memcpy(local.mac, state.settings.mac.data(), sizeof local.mac);
        local.mode = kMode;
        std::memcpy(local.ip, own, sizeof local.ip);
        local.audio_port = state.settings.audio_port;
        local.data_port = state.settings.data_port;
        local.audio_quality = state.voice->quality();
        local.digest_username = state.settings.user.data();
        local.digest_password = state.secret.data();
        local.server_realm = realm.data();
        local.server_nonce = "";

        const size_t length = sip_build(state.tx.data(), state.tx.size(), msg, &local);
        if (length != 0) {
            state.send_bytes(*to, state.tx.data(), length);
        }
    }

    static void send_raw(void *context, const sip_peer *to, const char *text) {
        of(context).send_bytes(*to, text, std::strlen(text));
    }

    // Only what is already known. OpenRRC's app_sip.c waits for the DNS server here
    static bool resolve(void *context, const char *host, uint8_t ip[4]) {
        const State &state = of(context);
        if (ipv4_parse(host, ip)) {
            return true;
        }
        if (state.peer_known && *host != '\0' && std::strcmp(host, state.settings.host.data()) == 0) {
            std::memcpy(ip, state.peer.data(), state.peer.size());
            return true;
        }
        return false;
    }

    static void rtp_on(void *context, const uint8_t peer[4], uint16_t peer_port, uint16_t local_port) {
        of(context).voice->enable(Ipv4{peer[0], peer[1], peer[2], peer[3]}, peer_port, local_port);
    }

    // The radio unit's "there is no such call" to a probe of this silence
    bool says_no_call(const Ipv4 &source) const {
        return probing && answer.method == SIP_METHOD_RESPONSE && answer.status == 200 &&
               answer.cseq_method == SIP_METHOD_BYE && std::strcmp(answer.call_id, probe_message.call_id) == 0 &&
               std::memcmp(source.data(), sip.peer.ip, source.size()) == 0 && sip.state == SIP_STATE_IN_CALL;
    }

    static void rtp_off(void *context) {
        State &state = of(context);
        state.radio->call_ended();
        state.voice->disable();
    }

    static void rtp_watch(void *context, uint8_t seconds) { of(context).voice->set_rx_timeout(seconds); }
    static void radio_data(void *context, const sip_msg *msg) { of(context).radio->sip_data(msg->body); }
    static void peer_ip(void *context, const uint8_t ip[4]) {
        of(context).radio->set_peer(Ipv4{ip[0], ip[1], ip[2], ip[3]});
    }
    static void log(void *context, uint8_t, const char *text) { of(context).listener->log(text); }

    // The audio settings of the radio unit's answer
    static void event(void *context, sip_parse_event event, int value, int extra) {
        State &state = of(context);
        Voice &voice = *state.voice;
        RadioLink &radio = *state.radio;
        switch (event) {
        case SIP_EVENT_PTIME:
            if ((value & 0xffff) >= kMinPtimeMs) {
                voice.load_ptime(static_cast<uint8_t>(value));
            }
            break;
        case SIP_EVENT_JITTER_SIZE:
            voice.set_jitter_depth(static_cast<uint8_t>(value));
            break;
        case SIP_EVENT_JITTER_DELAY:
            voice.set_jitter_start(static_cast<uint8_t>(value));
            break;
        case SIP_EVENT_USER_AGENT:
            if (value != 0) {
                voice.load_nano();
            } else {
                voice.load_configured();
            }
            radio.peer_announce(value != 0, static_cast<uint8_t>(extra));
            break;
        case SIP_EVENT_NANO_DEVICE:
            voice.load_nano();
            radio.peer_announce(true, RadioLink::kPeerModeUnknown);
            break;
        case SIP_EVENT_DATA_PORT:
            radio.set_data_port(static_cast<uint16_t>(value));
            break;
        case SIP_EVENT_DUAL_RX:  // One microphone and one speaker
        case SIP_EVENT_INVITE:   // This unit is never called
            break;
        }
    }
};

Call::Call() = default;
Call::~Call() = default;

bool Call::init(const ClientSettings &settings, Network &network, Voice &voice, RadioLink &radio,
                ClientListener &listener) {
    std::unique_ptr<State> fresh(new (std::nothrow) State{});
    if (!fresh) {
        return false;  // What was set up before stays
    }
    State &state = *fresh;
    state.network = &network;
    state.voice = &voice;
    state.radio = &radio;
    state.listener = &listener;
    state.settings = settings;
    state.peer_fixed = ipv4_parse(state.settings.host.data(), state.peer.data());
    state.peer_known = state.peer_fixed;
    std::snprintf(state.secret.data(), state.secret.size(), "%s%s", kSecretMarker.data(),
                  state.settings.password.data());

    sip_session_hal hal = {};
    hal.ctx = &state;
    hal.send = State::send;
    hal.send_raw = State::send_raw;
    hal.resolve = State::resolve;
    hal.rtp_enable = State::rtp_on;
    hal.rtp_disable = State::rtp_off;
    hal.radio_data = State::radio_data;
    hal.log = State::log;
    hal.peer_ip = State::peer_ip;
    hal.rtp_watch = State::rtp_watch;

    sip_session_config config = {};
    config.id.user = state.settings.caller_user.data();
    config.id.own_host = "";
    config.id.sip_port = settings.sip_port;
    config.id.peer_sip_port = settings.sip_port;
    config.id.control_panel = true;
    config.digest_password = state.secret.data();
    config.local_audio_port = settings.audio_port;
    sip_session_init(&state.sip, &hal, &config);
    state_ = std::move(fresh);
    return true;
}

void Call::command(int sip_command, const char *argument) {
    if (sip_command == SIP_CMD_CALL) {
        state_->last_status = 0;
    }
    sip_session_command(&state_->sip, static_cast<enum sip_command>(sip_command), argument);
}

void Call::hang_up() {
    command(SIP_CMD_HANGUP, nullptr);
}

CallState Call::state() const {
    return static_cast<CallState>(state_->sip.state);
}

void Call::set_state(int sip_state) {
    state_->sip.state = static_cast<enum sip_state>(sip_state);
}

bool Call::receive(const Ipv4 &source, uint16_t source_port, std::span<const uint8_t> data) {
    State &state = *state_;
    const std::string_view text{reinterpret_cast<const char *>(data.data()), data.size()};
    // A control unit is never called. OpenRRC would ring and could be made to answer, so an INVITE goes no further
    if (data.size() > SIP_RX_MAX || text.starts_with(kInvite)) {
        return false;
    }
    std::memcpy(state.rx.data(), data.data(), data.size());
    state.rx[data.size()] = '\0';

    // What belongs to a probe never reaches the session, which would take the sender for its peer
    (void)sip_parse(&state.answer, state.rx.data(), nullptr);
    if (std::string_view{state.answer.call_id}.starts_with(kProbeId)) {
        return state.says_no_call(source);
    }

    sip_peer peer = {};
    std::memcpy(peer.ip, source.data(), sizeof peer.ip);
    peer.port = source_port;
    sip_parse_hooks hooks = {};
    hooks.on_event = State::event;
    hooks.event_ctx = &state;

    const bool calling = state.sip.state == SIP_STATE_CALLING;
    if (sip_transport_receive(&state.sip, state.rx.data(), data.size(), &peer, &hooks) && calling) {
        const int status = response_status(text);
        if (status != 0) {
            state.last_status = status;
        }
    }
    return false;
}

void Call::probe() {
    State &state = *state_;
    if (!state.probing) {
        state.probing = true;
        ++state.silences;
    }
    sip_msg &message = state.probe_message;
    sip_prepare(&message, &state.probe_counters, &state.sip.cfg.id, SIP_METHOD_BYE, 0, &state.sip.msg.to,
                SIP_BODY_NONE);
    const uint8_t *own = state.sip.cfg.id.ip;
    std::snprintf(message.call_id, sizeof message.call_id, "%s%u@%u.%u.%u.%u", kProbeId.data(),
                  static_cast<unsigned>(state.silences), own[0], own[1], own[2], own[3]);
    State::send(&state, &state.sip.peer, &message);
}

void Call::forget_probes() {
    state_->probing = false;
}

void Call::set_own_address(const Ipv4 &address) {
    std::memcpy(state_->sip.cfg.id.ip, address.data(), address.size());
}

void Call::set_peer_address(const Ipv4 &address) {
    state_->peer = address;
    state_->peer_known = true;
}

void Call::forget_peer_address() {
    state_->peer_known = state_->peer_fixed;
}

bool Call::address_known() const {
    return state_->peer_known;
}

const Ipv4 &Call::peer_address() const {
    return state_->peer;
}

void Call::poll_tick() {
    sip_session_poll_tick(&state_->sip);
}

void Call::second_tick() {
    (void)sip_session_second_tick(&state_->sip);  // True on a timeout, which only OpenRRC's failure tone needs
}

void Call::rtp_timeout() {
    sip_session_rtp_timeout(&state_->sip);
}

ClientReason Call::end_reason(bool was_in_call) const {
    const State &state = *state_;
    if (was_in_call) {
        switch (state.sip.last_end) {
        case SIP_END_REMOTE:
            return ClientReason::kRemoteHangup;
        case SIP_END_AUDIO_TIMEOUT:
            return ClientReason::kAudioLost;
        case SIP_END_SIP_TIMEOUT:
            return ClientReason::kNoAnswer;
        default:
            return ClientReason::kNone;
        }
    }
    // The radio unit answers a wrong password with 403. A second challenge ends the call too (a stale one, or one that
    // the network delivered twice), but says nothing about the password
    if (state.last_status == 403) {
        return ClientReason::kWrongPassword;
    }
    return state.last_status >= 300 ? ClientReason::kRejected : ClientReason::kNoAnswer;
}

}  // namespace rrc
