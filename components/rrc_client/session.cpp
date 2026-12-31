#include "session.h"

#include <array>
#include <cstdio>
#include <new>

#include "call.h"
#include "cat_guard.h"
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
// While that silence lasts, the radio unit is asked this often whether it still has the call
constexpr uint32_t kProbeIntervalMs = 1000;
constexpr uint32_t kResolveRetryMs = 5500;    // As OpenRRC waits between two calls
constexpr uint32_t kResolveTimeoutMs = 15000;  // No answer at all: ask again
// The timer goes on this long after a connection ended: hang-up, release and the radio modes' own steps
constexpr uint32_t kTimerLingerMs = 3000;

// Steps of OpenRRC's scheduler, as wire_scheduler() of app_main.c has them
constexpr unsigned kStepRadio10ms = 2;
constexpr unsigned kStepSipPoll = 2;
constexpr unsigned kStepModePeriodic = 3;
constexpr unsigned kStepRtpHold = 6;
constexpr unsigned kStepRadio1s = 5;
constexpr unsigned kStepRtpTimeout = 6;
constexpr unsigned kStepRadioOpen = 7;

// The host may be empty: there is no radio unit then
bool usable(const ClientSettings &settings) {
    return settings.host.back() == '\0' && settings.password.back() == '\0' && settings.tx_limit_s != 0;
}

}  // namespace

struct Session::State {
    Network *network;
    CatOutput *display;
    ClientListener *listener;
    Keyer *keyer;
    ClientSettings settings;

    Voice voice;
    Call call;
    RadioLink radio;
    PttGate ptt;
    ProtocolClock clock;
    scheduler schedule;
    CatGuard guard;
    bool may_transmit;  // The start check has passed

    uint32_t now_ms;
    PttState keyed;           // As the listener knows it
    uint32_t keyed_since_ms;  // Since when keyed.on(), without a break
    bool network_up;
    Ipv4 own_address;
    bool sip_open;
    bool wanted;   // The user wants the connection
    bool refused;  // The password: no more calls until the user connects again
    ClientReason reason;
    CallState seen;  // Of the call, at the last look

    bool resolving;
    uint32_t resolve_started_ms;
    bool resolve_retry;
    uint32_t resolve_failed_ms;

    uint32_t heard_ms;  // Latest audio frame of the radio unit
    bool audio_lost;    // Nothing heard: no new PTT and no key down until a frame is accepted or a new call starts
    uint32_t probed_ms;  // The latest probe
    bool call_again;     // The radio unit had no call: the radio mode shall not wait with the next one

    ClientReason last_error;  // The latest reason there was, until a call comes up
    ConnectionStatus reported;

    bool timing;       // The timer is asked for
    uint32_t busy_ms;  // The latest time a connection was wanted or a call was up

    static State &of(void *context) { return *static_cast<State *>(context); }

    static void radio_10ms(void *context) { of(context).radio.tick_10ms(); }
    static void sip_poll(void *context) { of(context).call.poll_tick(); }
    static void mode_periodic(void *context) {
        State &state = of(context);
        state.radio.periodic();
        // Only now the mode has seen the call end. It would wait for the radio unit's next PS; before it calls again
        if (state.call_again) {
            state.call_again = false;
            if (state.wanted) {
                state.radio.set_connect_wanted(true);
            }
        }
    }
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

    // What the gate says now goes to the radio unit. OpenRRC would look at it at its next 100 ms
    void apply_ptt() {
        radio.set_ptt(ptt.active());
        radio.report_ptt();
        const PttState is = ptt.state();
        if (is == keyed) {
            return;
        }
        if (is.on() && !keyed.on()) {
            keyed_since_ms = now_ms;
            if (reason == ClientReason::kTxLimit) {
                reason = ClientReason::kNone;
            }
        }
        keyed = is;
        listener->ptt(is);
    }

    // PTT and key up, here and, as far as the link still works, at the radio unit. The CAT request is forgotten, and
    // a contact that is closed now must open before it counts again.
    void release() {
        ptt.block();
        apply_ptt();
        keyer->release();
    }

    void limit_transmit() {
        if (keyed.on() && in_call() && now_ms - keyed_since_ms >= settings.tx_limit_s * 1000u) {
            listener->log("PTT released: transmit time limit");
            release();
            reason = ClientReason::kTxLimit;
        }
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
            voice.set_configured_jitter(settings.jitter_size, settings.jitter_start);  // For the next call
        }
        if (is == CallState::kInCall) {
            audio_lost = false;
            release();
            reason = ClientReason::kNone;
            last_error = ClientReason::kNone;
            heard_ms = now_ms;
            call.forget_probes();
            radio.restore_mute();  // Forgotten if it is the user's own call
        } else if (was == CallState::kCalling) {
            reason = call.end_reason(false);
            refused = reason == ClientReason::kWrongPassword;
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
        if (in_call() && now - heard_ms >= kAudioLostMs) {
            if (!audio_lost) {
                release();
                audio_lost = true;
                reason = ClientReason::kAudioLost;
            }
            if (now - probed_ms >= kProbeIntervalMs) {
                probed_ms = now;
                call.probe();
            }
        }
        limit_transmit();
        return due.stalled;
    }

    // An audio frame of the radio unit was accepted. `stalled`: in this same entry, so the stall is still to be told
    void heard_audio(bool stalled) {
        heard_ms = now_ms;
        call.forget_probes();
        if (audio_lost) {
            release();  // What is held now must open first
            audio_lost = false;
        }
        if (reason == ClientReason::kAudioLost || (reason == ClientReason::kStalled && !stalled)) {
            reason = ClientReason::kNone;
        }
    }

    // The radio unit has no call any more: it restarted, or it gave up on us. Ours ends here, as after OpenRRC's audio
    // timeout, and the radio mode calls again. The BYE that goes out finds no call there
    void drop_dead_call() {
        listener->log("the radio unit has no call any more: calling again");
        call.rtp_timeout();
        observe();
        call_again = true;
    }

    void resolve_if_needed() {
        if (!wanted || refused || !network_up || call.address_known()) {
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
        radio.forget_mute();
        radio.poll();  // PS0; goes to the radio unit before the call ends
        call.hang_up();
        observe();
        refused = false;
        reason = ClientReason::kNone;
    }

    void to_radio(std::span<const uint8_t> data) {
        while (!data.empty()) {
            data = data.subspan(radio.cat_push(data));
            radio.poll();
        }
    }

    void log_dropped(const char *name) {
        std::array<char, 48> line;
        std::snprintf(line.data(), line.size(), "%s: CAT %s command dropped",
                      settings.transmit ? "transmit guard" : "receive only", name);
        listener->log(line.data());
    }

    // TX; and RX; of the display. A request that cannot be keyed now is dropped, not remembered
    void cat_ptt(CatPtt what, bool stalled) {
        if (what == CatPtt::kRelease) {
            if (ptt.request(false)) {
                apply_ptt();
            }
        } else if (!settings.transmit) {
            log_dropped("TX");
        } else if (!may_transmit) {
            listener->log("CAT TX dropped: the start check has not passed");
        } else if (!in_call() || audio_lost || stalled) {
            listener->log("CAT TX dropped: no call that hears the radio unit");
        } else if (ptt.request(true)) {
            apply_ptt();
        }
    }

    // The display's CAT reaches the radio command by command, without those that transmit
    void cat_from_display(std::span<const uint8_t> data, bool stalled) {
        for (const uint8_t byte : data) {
            const CatJudgement judged = guard.take(byte);
            if (judged.dropped != nullptr) {
                log_dropped(judged.dropped);
            }
            if (judged.ptt != CatPtt::kNone) {
                cat_ptt(judged.ptt, stalled);
            }
            to_radio(judged.forward);
        }
    }

    // What app_poll() does after each thing that happened
    void pass() {
        resolve_if_needed();
        radio.set_env(!(wanted && !refused && network_up && call.address_known()), voice.ptt_hold_ms());
        radio.poll();
        if (radio.take_switched_off()) {
            stop();
        }
        radio.update_outputs();
        // Our frames wait while the keyer's events go to the radio unit, which without transmit they never do
        voice.send(in_call(), radio.ptt_flag(), settings.transmit && keyer->rx_hold());
    }

    void keep_time() {
        if ((wanted && !refused) || call.state() != CallState::kIdle) {
            timing = true;
            busy_ms = now_ms;
        } else if (timing && now_ms - busy_ms >= kTimerLingerMs) {
            timing = false;
        }
        if (!timing) {
            clock.pause();
        }
    }

    void finish() {
        observe();
        pass();
        observe();
        if (refused) {
            reason = ClientReason::kWrongPassword;  // Whatever else happens meanwhile
        }
        keep_time();
        if (reason != ClientReason::kNone) {
            last_error = reason;
        }
        const ConnectionStatus status = this->status();
        if (status != reported) {
            reported = status;
            listener->status(status);
        }
    }

    ConnectionStatus status() const {
        return {.state = current(),
                .reason = reason,
                .last_error = last_error,
                .coding_rate_hz = in_call() ? voice.rate_hz() : 0};
    }
};

Session::Session() = default;
Session::~Session() = default;

bool Session::init(const ClientSettings &settings, const ClientPorts &ports) {
    if (!usable(settings)) {
        return false;
    }
    state_.reset(new (std::nothrow) State{});
    if (!state_) {
        return false;
    }
    State &state = *state_;
    state.network = &ports.network;
    state.display = &ports.display;
    state.listener = &ports.listener;
    state.keyer = &ports.keyer;
    state.settings = settings;
    if (!state.voice.init(settings, ports.network, ports.audio_lock, ports.tones, ports.listener, ports.listen) ||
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

bool Session::configurable() const {
    const State &state = *state_;
    return !state.wanted && state.call.state() != CallState::kCalling && !state.in_call();
}

// The call and the radio link start over with the new settings. The voice stays: the audio task is on it
bool Session::configure(const ClientSettings &settings, uint32_t now_ms) {
    State &state = *state_;
    state.enter(now_ms);
    if (!configurable() || !usable(settings)) {
        return false;
    }
    if (settings.same_radio_unit(state.settings)) {
        set_call_options(settings.tx_limit_s, {.size = settings.jitter_size, .start = settings.jitter_start}, now_ms);
        set_speaker_mute(settings.full_duplex, settings.ptt_off_mute_ms);
        return true;
    }
    if (!state.call.init(settings, *state.network, state.voice, state.radio, *state.listener) ||
        !state.radio.init(settings, *state.network, *state.display, state.call, state.voice, *state.listener)) {
        return false;
    }
    state.settings = settings;
    state.voice.configure(settings);
    state.seen = state.call.state();
    state.resolving = false;
    state.resolve_retry = false;
    state.refused = false;
    state.reason = ClientReason::kNone;
    // The sockets of the radio unit before
    state.network->close(SocketKind::kSip);
    state.network->close(SocketKind::kRadio);
    state.sip_open = false;
    if (state.network_up) {
        state.call.set_own_address(state.own_address);
        state.radio.set_network_up(true);
        state.sip_open = state.network->open(SocketKind::kSip, state.settings.sip_port, 0);
        state.radio.open();
    }
    state.radio.set_ptt(state.ptt.active());
    state.finish();
    return true;
}

void Session::set_call_options(uint16_t tx_limit_s, JitterPackets jitter, uint32_t now_ms) {
    State &state = *state_;
    state.enter(now_ms);
    state.settings.tx_limit_s = tx_limit_s;
    state.settings.jitter_size = jitter.size;
    state.settings.jitter_start = jitter.start;
    if (!state.in_call()) {
        state.voice.set_configured_jitter(jitter.size, jitter.start);
    }
    state.limit_transmit();
    state.finish();
}

void Session::allow_transmit() {
    state_->may_transmit = true;
}

void Session::set_speaker_volume(uint8_t step) {
    state_->voice.set_speaker_volume(step);
}

void Session::set_pc_volume(uint8_t step) {
    state_->voice.set_pc_volume(step);
}

void Session::set_speaker_mute(bool full_duplex, uint16_t ptt_off_mute_ms) {
    state_->voice.set_mute_options(full_duplex, ptt_off_mute_ms);
}

void Session::network_up(const Ipv4 &own_address, uint32_t now_ms) {
    State &state = *state_;
    state.enter(now_ms);
    state.network_up = true;
    state.own_address = own_address;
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
    if (state.settings.host.front() == '\0') {
        return;  // No radio unit
    }
    if (!state.wanted) {
        state.last_error = ClientReason::kNone;  // A new connection has no fault yet
    }
    state.wanted = true;
    state.refused = false;
    if (!state.in_call()) {
        state.radio.forget_mute();
    }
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
        if (state.call.receive(source, source_port, data)) {
            state.drop_dead_call();
        }
        break;
    case SocketKind::kRtp:
        if (state.voice.receive(source, source_port, data, now_ms)) {
            state.heard_audio(stalled);
        }
        break;
    case SocketKind::kRadio:
        state.radio.udp_receive(source, source_port, data);
        break;
    }
    state.finish();
}

void Session::name_resolved(std::string_view host, const Ipv4 *address, uint32_t now_ms) {
    State &state = *state_;
    state.enter(now_ms);
    state.resolving = false;
    if (host != state.settings.host.data()) {
        state.finish();  // Of the radio unit before: pass() asks for this one's
        return;
    }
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
    const bool stalled = state.enter(now_ms);
    state.cat_from_display(data, stalled);
    state.finish();
}

void Session::ptt_contact(bool closed, uint32_t now_ms) {
    State &state = *state_;
    state.enter(now_ms);
    if (!state.may_transmit) {
        return;  // The gate stays blocked: the contact must be told open afterwards
    }
    const PttState before = state.ptt.state();
    state.ptt.set(closed && state.settings.transmit);
    if (state.audio_lost) {
        state.ptt.block();  // There is no CAT request while nothing is heard, so this is the contact alone
    }
    if (state.ptt.state() != before) {
        state.apply_ptt();
    }
    state.finish();
}

bool Session::key_event(bool down, const KeyEventWire &wire, uint32_t now_ms) {
    State &state = *state_;
    if (!state.settings.transmit || !state.may_transmit) {
        return false;
    }
    // A key that goes down after a stall is stale, and one with nothing heard is blind. Up always goes out
    if (down && (state.audio_lost || state.clock.stalled_at(now_ms))) {
        return false;
    }
    if (!state.in_call() || !state.network_up) {
        return false;
    }
    state.radio.send_key_event(wire);
    return true;
}

void Session::audio_ready(uint32_t now_ms) {
    state_->enter(now_ms);
    state_->finish();
}

void Session::timer(uint32_t now_ms) {
    state_->enter(now_ms);
    state_->finish();
}

bool Session::audio_block(std::span<const int16_t> microphone, std::span<int16_t> speaker, std::span<int16_t> radio,
                          std::span<int16_t> pc) {
    return state_->voice.block(microphone, speaker, radio, pc);
}

bool Session::sends_microphone() const {
    return state_->voice.sends_microphone();
}

bool Session::needs_timer() const {
    return state_->timing;
}

ReceiveStats Session::receive_counts() const {
    return state_->voice.counts();
}

ReceiveStats Session::take_receive_stats() {
    return state_->voice.take_stats();
}

PttState Session::ptt() const {
    return state_->keyed;
}

uint32_t Session::ptt_on_ms(uint32_t now_ms) const {
    return state_->keyed.on() ? now_ms - state_->keyed_since_ms : 0;
}

uint32_t Session::frames_sent() const {
    return state_->voice.frames_sent();
}

ClientState Session::state() const {
    return state_->current();
}

ClientReason Session::reason() const {
    return state_->reason;
}

ConnectionStatus Session::status() const {
    return state_->status();
}

}  // namespace rrc
