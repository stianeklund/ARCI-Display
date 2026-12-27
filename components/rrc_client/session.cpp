#include "session.h"

#include <new>

#include "call.h"
#include "protocol_clock.h"
#include "ptt_gate.h"
#include "radio_link.h"
#include "voice.h"

extern "C" {
#include "app/scheduler.h"
}

namespace rrc {
namespace {

// Nothing from the radio unit for this long in a call: PTT and key are released. A radio unit that transmits sends
// one frame a second, and OpenRRC's own 3 s would end a transmission after two lost ones
constexpr uint32_t kAudioLostMs = 5000;
constexpr uint32_t kResolveRetryMs = 5500;    // As OpenRRC waits between two calls
constexpr uint32_t kResolveTimeoutMs = 15000;  // No answer at all: ask again

// Steps of OpenRRC's scheduler, as wire_scheduler() of app_main.c has them
constexpr unsigned kStepRadio10ms = 2;
constexpr unsigned kStepSipPoll = 2;
constexpr unsigned kStepModePeriodic = 3;
constexpr unsigned kStepRtpHold = 6;
constexpr unsigned kStepRadio1s = 5;
constexpr unsigned kStepRtpTimeout = 6;
constexpr unsigned kStepRadioOpen = 7;

}  // namespace

struct Session::State {
    Network *network;
    ClientListener *listener;
    Keyer *keyer;
    ClientSettings settings;

    Voice voice;
    Call call;
    RadioLink radio;
    PttGate ptt;
    ProtocolClock clock;
    scheduler schedule;

    uint32_t now_ms;
    bool network_up;
    bool sip_open;
    bool wanted;  // The user wants the connection
    ClientReason reason;
    CallState seen;  // Of the call, at the last look

    bool resolving;
    uint32_t resolve_started_ms;
    bool resolve_retry;
    uint32_t resolve_failed_ms;

    uint32_t heard_ms;  // Latest audio frame of the radio unit
    bool audio_lost;    // Nothing heard: no new PTT and no key down until a frame is accepted or a new call starts

    ClientState reported_state;
    ClientReason reported_reason;

    static State &of(void *context) { return *static_cast<State *>(context); }

    static void radio_10ms(void *context) { of(context).radio.tick_10ms(); }
    static void sip_poll(void *context) { of(context).call.poll_tick(); }
    static void mode_periodic(void *context) { of(context).radio.periodic(); }
    static void rtp_hold(void *context) { of(context).voice.hold_tick(); }
    static void radio_1s(void *context) { of(context).radio.tick_1s(); }
    static void radio_open(void *context) { of(context).radio.open(); }
    static void rtp_timeout(void *context) {
        State &state = of(context);
        state.call.second_tick();
        if (state.voice.count_rx_timeout()) {
            state.call.rtp_timeout();
            state.radio.note_sip_error();
        }
    }

    bool in_call() const { return call.state() == CallState::kInCall; }

    // PTT and key up, here and, as far as the link still works, at the radio unit. A contact that is closed now must
    // open before it counts again.
    void release() {
        ptt.block();
        radio.set_ptt(ptt.active());
        radio.report_ptt();
        keyer->release();
    }

    ClientState current() const {
        switch (call.state()) {
        case CallState::kInCall:
            return ClientState::kInCall;
        case CallState::kCalling:
            return ClientState::kCalling;
        default:
            break;
        }
        if (!wanted) {
            return ClientState::kIdle;
        }
        if (reason != ClientReason::kNone) {
            return ClientState::kError;
        }
        return call.address_known() ? ClientState::kCalling : ClientState::kResolving;
    }

    // The session and the radio modes change the call by themselves: act on what they did
    void observe() {
        const CallState is = call.state();
        if (is == seen) {
            return;
        }
        const CallState was = seen;
        seen = is;
        if (was == CallState::kInCall) {
            release();
            reason = call.end_reason(true);
        }
        if (is == CallState::kInCall) {
            audio_lost = false;
            release();
            reason = ClientReason::kNone;
            heard_ms = now_ms;
        } else if (was == CallState::kCalling) {
            reason = call.end_reason(false);
        }
        // Before the next call the name is looked up again
        if ((was == CallState::kCalling || was == CallState::kInCall) && is != CallState::kInCall && wanted) {
            call.forget_peer_address();
        }
    }

    // True if the engine stood still until now
    bool enter(uint32_t now) {
        now_ms = now;
        const ProtocolClock::Due due = clock.advance(now);
        if (due.stalled) {
            release();
            // Outside a call a stall leaves nothing to tell, and a loss of audio stays the reason
            if (in_call() && !audio_lost) {
                reason = ClientReason::kStalled;
            }
            heard_ms = now;  // Nothing could be heard meanwhile: that says nothing about the radio unit
        }
        for (uint32_t i = 0; i < due.ticks; ++i) {
            radio.tick_1ms();
            scheduler_signal_tick(&schedule);
            scheduler_service(&schedule);
            observe();
        }
        if (in_call() && now - heard_ms >= kAudioLostMs && !audio_lost) {
            release();
            audio_lost = true;
            reason = ClientReason::kAudioLost;
        }
        return due.stalled;
    }

    // An audio frame of the radio unit was accepted. `stalled`: in this same entry, so the stall is still to be told
    void heard_audio(bool stalled) {
        heard_ms = now_ms;
        if (audio_lost) {
            release();  // What is held now must open first
            audio_lost = false;
        }
        if (reason == ClientReason::kAudioLost || reason == ClientReason::kUnsupportedAudio ||
            (reason == ClientReason::kStalled && !stalled)) {
            reason = ClientReason::kNone;
        }
    }

    void resolve_if_needed() {
        if (!wanted || !network_up || call.address_known()) {
            return;
        }
        if (resolving && now_ms - resolve_started_ms < kResolveTimeoutMs) {
            return;
        }
        if (resolve_retry && now_ms - resolve_failed_ms < kResolveRetryMs) {
            return;
        }
        resolving = true;
        resolve_retry = false;
        resolve_started_ms = now_ms;
        network->resolve(settings.host.data());
    }

    // The user's disconnect, or the display switched the radio off
    void stop() {
        release();  // While the link still works
        wanted = false;
        radio.set_connect_wanted(false);
        radio.poll();  // PS0; goes to the radio unit before the call ends
        call.hang_up();
        observe();
        reason = ClientReason::kNone;
    }

    // What app_poll() does after each thing that happened
    void pass() {
        resolve_if_needed();
        radio.set_env(!(wanted && network_up && call.address_known()), voice.ptt_hold_ms());
        radio.poll();
        if (radio.take_switched_off()) {
            stop();
        }
        radio.update_outputs();
        voice.send(in_call(), radio.ptt_flag(), keyer->rx_hold());
    }

    void finish() {
        observe();
        pass();
        observe();
        const ClientState state = current();
        if (state != reported_state || reason != reported_reason) {
            reported_state = state;
            reported_reason = reason;
            listener->status(state, reason);
        }
    }
};

Session::Session() = default;
Session::~Session() = default;

bool Session::init(const ClientSettings &settings, const ClientPorts &ports) {
    if (settings.host.front() == '\0' || settings.host.back() != '\0' || settings.password.back() != '\0') {
        return false;
    }
    state_.reset(new (std::nothrow) State{});
    if (!state_) {
        return false;
    }
    State &state = *state_;
    state.network = &ports.network;
    state.listener = &ports.listener;
    state.keyer = &ports.keyer;
    state.settings = settings;
    if (!state.voice.init(settings, ports.network, ports.audio_lock, ports.tones, ports.listener) ||
        !state.call.init(settings, ports.network, state.voice, state.radio, ports.listener) ||
        !state.radio.init(settings, ports.network, ports.display, state.call, state.voice, ports.listener)) {
        state_.reset();
        return false;
    }

    scheduler &schedule = state.schedule;
    scheduler_init(&schedule);
    scheduler_set_step(&schedule, SCHEDULER_GROUP_10MS, kStepRadio10ms, State::radio_10ms, &state);
    scheduler_set_step(&schedule, SCHEDULER_GROUP_100MS, kStepSipPoll, State::sip_poll, &state);
    scheduler_set_step(&schedule, SCHEDULER_GROUP_100MS, kStepModePeriodic, State::mode_periodic, &state);
    scheduler_set_step(&schedule, SCHEDULER_GROUP_100MS, kStepRtpHold, State::rtp_hold, &state);
    scheduler_set_step(&schedule, SCHEDULER_GROUP_1S, kStepRadio1s, State::radio_1s, &state);
    scheduler_set_step(&schedule, SCHEDULER_GROUP_1S, kStepRtpTimeout, State::rtp_timeout, &state);
    scheduler_set_step(&schedule, SCHEDULER_GROUP_1S, kStepRadioOpen, State::radio_open, &state);
    return true;
}

void Session::network_up(const Ipv4 &own_address, uint32_t now_ms) {
    State &state = *state_;
    state.enter(now_ms);
    state.network_up = true;
    state.call.set_own_address(own_address);
    state.radio.set_network_up(true);
    if (!state.sip_open) {
        state.sip_open = state.network->open(SocketKind::kSip, state.settings.sip_port, 0);
    }
    state.radio.open();
    if (state.reason == ClientReason::kNetworkDown) {
        state.reason = ClientReason::kNone;
    }
    state.finish();
}

void Session::network_down(uint32_t now_ms) {
    State &state = *state_;
    state.enter(now_ms);
    state.release();
    state.network_up = false;
    state.resolving = false;
    state.call.hang_up();
    state.radio.set_network_up(false);
    state.observe();
    state.reason = ClientReason::kNetworkDown;
    state.finish();
}

void Session::connect(uint32_t now_ms) {
    State &state = *state_;
    state.enter(now_ms);
    state.wanted = true;
    state.reason = ClientReason::kNone;
    state.resolve_retry = false;
    state.radio.set_connect_wanted(true);
    state.finish();
}

void Session::disconnect(uint32_t now_ms) {
    State &state = *state_;
    state.enter(now_ms);
    state.stop();
    state.finish();
}

void Session::datagram(SocketKind kind, const Ipv4 &source, uint16_t source_port, std::span<const uint8_t> data,
                       uint32_t now_ms) {
    State &state = *state_;
    const bool stalled = state.enter(now_ms);
    switch (kind) {
    case SocketKind::kSip:
        state.call.receive(source, source_port, data);
        break;
    case SocketKind::kRtp:
        switch (state.voice.receive(source, source_port, data, now_ms)) {
        case Voice::Received::kAccepted:
            state.heard_audio(stalled);
            break;
        case Voice::Received::kUnsupported:
            state.heard_ms = now_ms;
            state.reason = ClientReason::kUnsupportedAudio;
            break;
        case Voice::Received::kDropped:
            break;
        }
        break;
    case SocketKind::kRadio:
        state.radio.udp_receive(source, source_port, data);
        break;
    }
    state.finish();
}

void Session::name_resolved(const Ipv4 *address, uint32_t now_ms) {
    State &state = *state_;
    state.enter(now_ms);
    state.resolving = false;
    if (address != nullptr) {
        state.call.set_peer_address(*address);
        if (state.reason == ClientReason::kNameNotResolved) {
            state.reason = ClientReason::kNone;
        }
    } else {
        state.resolve_retry = true;
        state.resolve_failed_ms = now_ms;
        state.reason = ClientReason::kNameNotResolved;
    }
    state.finish();
}

void Session::cat_input(std::span<const uint8_t> data, uint32_t now_ms) {
    State &state = *state_;
    state.enter(now_ms);
    while (!data.empty()) {
        data = data.subspan(state.radio.cat_push(data));
        state.radio.poll();
    }
    state.finish();
}

void Session::ptt_contact(bool closed, uint32_t now_ms) {
    State &state = *state_;
    state.enter(now_ms);
    const bool before = state.ptt.active();
    state.ptt.set(closed);
    if (state.audio_lost) {
        state.ptt.block();
    }
    if (state.ptt.active() != before) {
        // OpenRRC would look at the contact at its next 100 ms
        state.radio.set_ptt(state.ptt.active());
        state.radio.report_ptt();
    }
    state.finish();
}

void Session::key_event(bool down, const KeyEventWire &wire, uint32_t now_ms) {
    State &state = *state_;
    // A key that goes down after a stall is stale, and one with nothing heard is blind. Up always goes out
    if (down && (state.audio_lost || state.clock.stalled_at(now_ms))) {
        return;
    }
    if (state.in_call() && state.network_up) {
        state.radio.send_key_event(wire);
    }
}

void Session::audio_ready(uint32_t now_ms) {
    state_->enter(now_ms);
    state_->finish();
}

void Session::timer(uint32_t now_ms) {
    state_->enter(now_ms);
    state_->finish();
}

bool Session::audio_block(std::span<const int16_t> microphone, std::span<int16_t> speaker) {
    return state_->voice.block(microphone, speaker);
}

ClientState Session::state() const {
    return state_->current();
}

ClientReason Session::reason() const {
    return state_->reason;
}

}  // namespace rrc
