#include "voice.h"

#include <algorithm>
#include <array>
#include <new>

#include "stream_meter.h"

extern "C" {
#include "audio/audio_coding.h"
#include "audio/audio_mixer.h"
#include "rtp/rtp.h"
}

namespace rrc {
namespace {

constexpr uint8_t kNanoPacketMs = 40;
constexpr uint8_t kMinPtimeMs = 20;  // A shorter a=ptime is not taken over, as in OpenRRC
constexpr uint8_t kMode = 20;        // Program mode of the radio control: TS-590 and TS-480
constexpr size_t kToneChunk = 16;
constexpr uint8_t kPayloadTypeMask = 0x7f;

// Of the RTP frame, with OpenRRC's header behind it
uint16_t sequence_of(std::span<const uint8_t> frame) {
    return static_cast<uint16_t>(frame[2] << 8 | frame[3]);
}
uint32_t timestamp_of(std::span<const uint8_t> frame) {
    return static_cast<uint32_t>(frame[4]) << 24 | static_cast<uint32_t>(frame[5]) << 16 |
           static_cast<uint32_t>(frame[6]) << 8 | frame[7];
}
uint16_t samples_of(std::span<const uint8_t> frame) {
    return static_cast<uint16_t>(frame[14] | frame[15] << 8);
}

}  // namespace

struct Voice::State {
    Network *network;
    AudioLock *lock;
    ToneSource *tones;
    ClientListener *listener;
    ClientSettings settings;

    rtp_env env;
    ::rtp rtp;
    audio_coding coding;
    audio_mixer mixer;

    uint32_t now_ms;
    bool heard;    // RTP accepted a frame of the peer
    bool tx_open;  // The microphone goes out. Under the lock.
    std::array<ToneSample, kToneChunk> tone;
    size_t tone_index;
    StreamMeter meter;
    ReceiveStats earlier;  // Of the calls before this one

    static State &of(void *context) { return *static_cast<State *>(context); }

    static bool udp_open(void *context, uint16_t local_port, uint8_t tos) {
        return of(context).network->open(SocketKind::kRtp, local_port, tos);
    }
    static void udp_close(void *context) { of(context).network->close(SocketKind::kRtp); }
    static void udp_send(void *context, const uint8_t ip[4], uint16_t port, const uint8_t *data, size_t len) {
        // A lost audio frame is not sent again
        (void)of(context).network->send(SocketKind::kRtp, Ipv4{ip[0], ip[1], ip[2], ip[3]}, port, {data, len});
    }
    static void heard_peer(void *context) { of(context).heard = true; }
    static void log(void *context, uint8_t, const char *text) { of(context).listener->log(text); }
    static void audio_lock(void *context, bool locked) {
        if (locked) {
            of(context).lock->lock();
        } else {
            of(context).lock->unlock();
        }
    }
    static uint32_t clock_ms(void *context) { return of(context).now_ms; }

    // The codec stays at 8 kHz
    static void set_sample_rate(void *, uint16_t) {}
    static void input_highpass(void *) {}

    static void tones_step(void *context, audio_tone_mix *out) {
        State &state = of(context);
        const ToneSample &sample = state.tone[state.tone_index];
        out->local_active = sample.active;
        out->local = sample.level;
    }
};

Voice::Voice() = default;
Voice::~Voice() = default;

bool Voice::supported_quality(int index) {
    return index >= 0 && audio_coding_rate(AUDIO_CODING_BASE + index) == kSampleRateHz;
}

bool Voice::init(const ClientSettings &settings, Network &network, AudioLock &lock, ToneSource &tones,
                 ClientListener &listener) {
    if (!supported_quality(settings.audio_quality)) {
        return false;
    }
    state_.reset(new (std::nothrow) State{});
    if (!state_) {
        return false;
    }
    State &state = *state_;
    state.network = &network;
    state.lock = &lock;
    state.tones = &tones;
    state.listener = &listener;
    state.settings = settings;

    state.env.control_panel = true;
    state.env.mode = kMode;
    state.env.tx_mode = RTP_TX_NORMAL;

    rtp_hal hal = {};
    hal.ctx = &state;
    hal.udp_open = State::udp_open;
    hal.udp_close = State::udp_close;
    hal.udp_send = State::udp_send;
    hal.link_lost_clear = State::heard_peer;
    hal.log = State::log;
    hal.audio_lock = State::audio_lock;
    hal.now_ms = State::clock_ms;
    rtp_init(&state.rtp, &hal, &state.env);
    rtp_set_smooth_playout(&state.rtp, true);  // Frames stay valid without the engine having to pop them
    rtp_set_concealment(&state.rtp, settings.conceal);
    rtp_set_adaptive_delay(&state.rtp, settings.adaptive_delay);

    audio_coding_hal coding_hal = {};
    coding_hal.ctx = &state;
    coding_hal.set_sample_rate = State::set_sample_rate;
    coding_hal.apply_input_highpass = State::input_highpass;
    audio_coding_init(&state.coding, &coding_hal);

    audio_mixer_hal mixer_hal = {};
    mixer_hal.ctx = &state;
    mixer_hal.tones_step = State::tones_step;
    audio_mixer_init(&state.mixer, &mixer_hal, &state.rtp, &state.coding);
    state.mixer.sw.control_panel = true;
    state.mixer.sw.rx_to_dac = true;
    state.mixer.sw.tx_enabled = true;

    load_configured();
    return true;
}

void Voice::enable(const Ipv4 &peer, uint16_t peer_port, uint16_t local_port) {
    // OpenRRC counts anew with each call
    ReceiveStats &earlier = state_->earlier;
    rtp_stats now = {};
    rtp_stats_snapshot(&state_->rtp, &now);
    earlier.frames += now.rx_packets;
    earlier.lost += now.rx_lost;
    earlier.late += now.rx_late;
    rtp_stats_reset(&state_->rtp);
    state_->meter.restart();
    if (!rtp_enable(&state_->rtp, peer.data(), peer_port, peer.data(), local_port)) {
        state_->listener->log("rtp: no socket, the call has no sound");
    }
}

void Voice::disable() {
    rtp_disable(&state_->rtp);
}

void Voice::set_rx_timeout(uint8_t seconds) {
    rtp_set_rx_timeout(&state_->rtp, seconds);
}

Voice::Received Voice::receive(const Ipv4 &source, uint16_t source_port, std::span<const uint8_t> data,
                               uint32_t now_ms) {
    State &state = *state_;
    ::rtp &rtp = state.rtp;
    state.now_ms = now_ms;

    // The mixer would play a coding of another rate too slowly or too fast. Keep the call alive, play nothing.
    if (data.size() >= RTP_DATA_OFFSET) {
        const uint16_t rate = audio_coding_rate(data[1] & kPayloadTypeMask);
        if (rate != 0 && rate != kSampleRateHz) {
            if (!rtp.open || !std::equal(source.begin(), source.end(), rtp.accept_ip)) {
                return Received::kDropped;
            }
            rtp.rx_activity = RTP_RX_ACTIVITY_TICKS;
            rtp.rx_timeout = RTP_RX_TIMEOUT_TICKS;
            return Received::kUnsupported;
        }
    }

    state.heard = false;
    rtp_receive(&rtp, source.data(), source_port, data.data(), data.size());
    if (!state.heard) {
        return Received::kDropped;
    }
    if (data.size() >= RTP_DATA_OFFSET) {
        state.meter.frame(sequence_of(data), timestamp_of(data), samples_of(data), now_ms);
    }
    return Received::kAccepted;
}

ReceiveStats Voice::take_stats() {
    rtp_stats now = {};
    rtp_stats_snapshot(&state_->rtp, &now);
    ReceiveStats stats = state_->earlier;
    stats.frames += now.rx_packets;
    stats.lost += now.rx_lost;
    stats.late += now.rx_late;
    stats.longest_gap_ms = state_->meter.take_longest_gap_ms();
    stats.keep_alive_only = state_->meter.keep_alive_only();
    return stats;
}

void Voice::send(bool call_active, uint8_t ptt_flag, bool tx_inhibit) {
    State &state = *state_;
    state.env.call_active = call_active;
    state.env.ptt_state = ptt_flag;
    state.env.tx_inhibit = tx_inhibit;
    {
        const AudioGuard guard(*state.lock);
        // Without PTT the few frames that still go out carry silence, not the microphone
        state.tx_open = state.settings.transmit && call_active && ptt_flag != 0;
    }
    rtp_send(&state.rtp);
}

void Voice::hold_tick() {
    rtp_hold_tick(&state_->rtp);
}

bool Voice::count_rx_timeout() {
    ::rtp &rtp = state_->rtp;
    return rtp.rx_timeout != 0 && --rtp.rx_timeout == 0;
}

void Voice::load_configured() {
    const ClientSettings &settings = state_->settings;
    {
        const AudioGuard guard(*state_->lock);
        audio_coding_set_packet_ms(&state_->coding, settings.packet_ms);
    }
    set_quality(settings.audio_quality);
    set_jitter_depth(settings.jitter_size);
    set_jitter_start(settings.jitter_start);
}

void Voice::load_nano() {
    {
        const AudioGuard guard(*state_->lock);
        audio_coding_set_packet_ms(&state_->coding, kNanoPacketMs);
    }
    set_quality(0);
}

void Voice::load_ptime(uint8_t ms) {
    if (ms < kMinPtimeMs) {
        return;
    }
    {
        const AudioGuard guard(*state_->lock);
        audio_coding_set_packet_ms(&state_->coding, ms);
    }
    set_quality(0);
}

void Voice::set_jitter_depth(uint8_t depth) {
    rtp_set_jitter_depth(&state_->rtp, depth);
}

void Voice::set_jitter_start(uint8_t start) {
    rtp_set_jitter_start(&state_->rtp, start);
}

void Voice::set_quality(int index) {
    if (!supported_quality(index)) {
        state_->listener->log("audio: coding refused, it is not 8 kHz");
        return;
    }
    const AudioGuard guard(*state_->lock);
    audio_coding_select(&state_->coding, index);
}

uint8_t Voice::quality() const {
    return static_cast<uint8_t>(state_->coding.coding - AUDIO_CODING_BASE);
}

void Voice::speaker_mute(bool mute) {
    const AudioGuard guard(*state_->lock);
    audio_mixer_ptt_mute(&state_->mixer, mute, false, 0);
}

uint16_t Voice::ptt_hold_ms() const {
    return static_cast<uint16_t>(state_->coding.packet_ms * rtp_ptt_hold_packets(&state_->rtp));
}

bool Voice::block(std::span<const int16_t> microphone, std::span<int16_t> speaker) {
    State &state = *state_;
    const size_t samples = std::min(microphone.size(), speaker.size());
    bool ready = false;
    for (size_t done = 0; done < samples;) {
        const size_t count = std::min(samples - done, kToneChunk);
        // The sidetone has its own lock: render it before taking ours
        state.tones->render_tone({state.tone.data(), count});

        const AudioGuard guard(*state.lock);
        for (size_t i = 0; i < count; ++i) {
            state.tone_index = i;
            const int32_t in = state.tx_open ? static_cast<int32_t>(microphone[done + i]) * 65536 : 0;
            audio_mixer_tick(&state.mixer, in, in);
            int32_t out = state.mixer.out_l;
            // Two receivers of a stereo peer on one speaker
            if (state.mixer.rx.stereo && !state.mixer.mute && !state.tone[i].active) {
                out = (state.mixer.out_l >> 1) + (state.mixer.out_r >> 1);
            }
            speaker[done + i] = static_cast<int16_t>(out >> 16);
        }
        done += count;
        ready = state.rtp.tx_ready != 0xff;
    }
    return ready;
}

}  // namespace rrc
