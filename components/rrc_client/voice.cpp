#include "voice.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdio>
#include <new>

#include "board_audio_format.h"
#include "gain_ramp.h"
#include "rate_converter.h"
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
constexpr uint8_t kPayloadTypeMask = 0x7f;
// Codec samples converted in one go: a whole number of mixer ticks with every factor (6, 4, 3 and 2)
constexpr size_t kChunk = 12;
static_assert(board_audio::kBlockSamples % kChunk == 0);
constexpr uint32_t kMaxPacketUs = AUDIO_PACKET_MS_MAX * 1000;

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

// What OpenRRC counted in one call, added to the counts of the calls before it
void add(ReceiveStats &stats, const rtp_stats &call) {
    stats.frames += call.rx_packets;
    stats.lost += call.rx_lost;
    stats.late += call.rx_late;
    stats.overflow += call.rx_overflow;
    stats.underrun += call.rx_underrun;
    stats.gap_filled += call.rx_gap_filled;
    if (call.queue_min != RTP_QUEUE_MIN_UNSET && (stats.queue_min == 0 || call.queue_min < stats.queue_min)) {
        stats.queue_min = call.queue_min;
    }
    stats.queue_max = std::max<uint32_t>(stats.queue_max, call.queue_max);
}

// At unity the samples are left alone
void apply_volume(std::span<int16_t> sound, GainRamp volume) {
    if (volume.unity()) {
        return;
    }
    for (int16_t &sample : sound) {
        sample = static_cast<int16_t>(sample * volume.next() >> 15);
    }
}

}  // namespace

// The filters' taps must be 16-byte aligned. The compiler takes that for granted in all that `new` returns, but the heap
// of ESP-IDF gives 4. Only for more than 16 does `new` pass the alignment on
struct alignas(2 * kTapAlignment) Voice::State {
    Network *network;
    AudioLock *lock;
    ToneSource *tones;
    ClientListener *listener;
    ListenFilter *listen;  // The audio task's alone
    ClientSettings settings;

    rtp_env env;
    ::rtp rtp;
    audio_coding coding;
    audio_mixer mixer;

    uint32_t now_ms;
    bool heard;    // RTP accepted a frame of the peer
    bool tx_open;  // The microphone goes out. Under the lock.
    std::atomic<bool> sends_microphone;  // tx_open, and the frames are not held back
    bool keyed;    // The radio control has PTT on

    RateFilters filters;
    Upsampler to_codec{filters, RateFilters::kMaxFactor};
    Downsampler from_codec{filters, RateFilters::kMaxFactor};
    unsigned factor{RateFilters::kMaxFactor};  // Codec rate / rate of the coding
    GainRamp volume;                            // Of the radio's sound in the speaker. Under the lock.
    GainRamp pc_volume;                         // Of the radio's sound to the PC. Under the lock.
    std::array<ToneSample, board_audio::kBlockSamples> tone;  // Audio task only

    // What the frames that arrive carry, and the jitter buffer as configured, in packets of coding.packet_ms
    uint8_t received_coding;
    uint32_t received_us;  // Sound in one frame, 0 before the first
    uint32_t heard_rate_hz;  // Of this call's frames, 0 before the first
    uint8_t jitter_size;
    uint8_t jitter_start;
    StreamMeter meter;
    ReceiveStats earlier;  // Of the calls before this one
    uint32_t sent;         // Frames to the radio unit
    // Frames that the full jitter queue dropped on arrival, a bit for each sequence number modulo 64. Under the lock
    uint64_t dropped;

    static uint64_t bit_of(uint16_t sequence) { return uint64_t{1} << (sequence % 64); }

    static State &of(void *context) { return *static_cast<State *>(context); }

    static bool udp_open(void *context, uint16_t local_port, uint8_t tos) {
        return of(context).network->open(SocketKind::kRtp, local_port, tos);
    }
    static void udp_close(void *context) { of(context).network->close(SocketKind::kRtp); }
    static void udp_send(void *context, const uint8_t ip[4], uint16_t port, const uint8_t *data, size_t len) {
        ++of(context).sent;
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

    // From the coding's selection, under the lock
    static void set_sample_rate(void *context, uint16_t hz) {
        State &state = of(context);
        // The mute delay counts samples: what is left of a running one keeps its time at the new rate
        if (state.mixer.mute_hold != 0) {
            const uint32_t left = state.mixer.mute_hold * uint32_t{hz} / state.rate_of_mixer();
            state.mixer.mute_hold = static_cast<uint16_t>(std::max<uint32_t>(left, 1));
        }
        state.factor = board_audio::kSampleRateHz / hz;
        state.to_codec.set_factor(state.factor);
        state.from_codec.set_factor(state.factor);
    }
    static void input_highpass(void *) {}

    // Of the coding: the mixer ticks once for each sample of it
    uint32_t rate_of_mixer() const { return board_audio::kSampleRateHz / factor; }

    // Under the lock. Mutes while keyed, else starts the mute delay
    void apply_mute() {
        // OpenRRC takes the delay as milliseconds at 8 kHz: it counts 8 samples for each
        const auto off_delay = static_cast<uint16_t>(settings.ptt_off_mute_ms * rate_of_mixer() / 8000);
        audio_mixer_ptt_mute(&mixer, keyed, settings.full_duplex, off_delay);
    }

    // Under the lock. The coding of a frame of the radio unit comes into force
    void take_over(uint8_t number) {
        if (number != coding.coding) {
            audio_coding_select(&coding, number - AUDIO_CODING_BASE);
        }
    }

    // Under the lock. kChunk samples each way
    void convert(std::span<const int16_t> microphone, std::span<int16_t> speaker) {
        std::array<int16_t, kChunk / 2> in{}, out;  // At the coding's rate: a factor of 2 or more
        const size_t ticks = kChunk / factor;
        if (tx_open) {
            from_codec.process(microphone, std::span(in).first(ticks));
        }
        for (size_t i = 0; i < ticks; ++i) {
            const int32_t sample = static_cast<int32_t>(in[i]) * 65536;
            audio_mixer_tick(&mixer, sample, sample);
            int32_t mixed = mixer.out_l;
            // Two receivers of a stereo peer on one speaker
            if (mixer.rx.stereo && !mixer.mute) {
                mixed = (mixer.out_l >> 1) + (mixer.out_r >> 1);
            }
            out[i] = static_cast<int16_t>(mixed >> 16);
        }
        to_codec.process(std::span(out).first(ticks), speaker);

        // A frame that is being played sets the coding. Not while we transmit: what plays then may be an old keep-alive
        if (!tx_open && mixer.rx.data != nullptr) {
            take_over(mixer.rx.coding);
        }
    }

    // A datagram holds 320 bytes of sound, so codings of a higher rate have shorter packets than configured. The
    // jitter buffer then takes more of them and keeps its time
    void apply_jitter() {
        const uint32_t configured_us = coding.packet_ms * 1000;
        const uint32_t packet_us = received_us != 0 ? received_us : configured_us;
        const auto packets = [&](uint8_t configured) {
            return std::max<uint32_t>(configured, (configured * configured_us + packet_us - 1) / packet_us);
        };
        const uint32_t size = std::min<uint32_t>(packets(jitter_size), RTP_JITTER_DEPTH_MAX);
        rtp_set_jitter_depth(&rtp, static_cast<uint8_t>(size));
        rtp_set_jitter_start(&rtp, static_cast<uint8_t>(std::min(packets(jitter_start), size - 1)));
    }

    // What an accepted frame carries
    void follow(std::span<const uint8_t> frame) {
        const uint8_t number = frame[1] & kPayloadTypeMask;
        const uint32_t rate = audio_coding_rate(number);
        if (rate == 0) {
            return;
        }
        heard_rate_hz = rate;
        // While we transmit the radio unit sends keep-alives only, too few for the mixer to play them: their coding
        // comes into force as they arrive
        if (tx_open) {
            const AudioGuard guard(*lock);
            take_over(number);
        }
        const uint32_t us = samples_of(frame) * 1000u / (rate / 1000);
        if (us == 0 || us > kMaxPacketUs || (number == received_coding && us == received_us)) {
            return;
        }
        received_coding = number;
        received_us = us;
        apply_jitter();
        std::array<char, 64> line;
        std::snprintf(line.data(), line.size(), "audio: coding %u, %u Hz, packets of %u us",
                      static_cast<unsigned>(number), static_cast<unsigned>(rate), static_cast<unsigned>(us));
        listener->log(line.data());
    }
};

Voice::Voice() = default;
Voice::~Voice() = default;

bool Voice::init(const ClientSettings &settings, Network &network, AudioLock &lock, ToneSource &tones,
                 ClientListener &listener, ListenFilter &listen) {
    state_.reset(new (std::nothrow) State{});
    if (!state_) {
        return false;
    }
    State &state = *state_;
    state.network = &network;
    state.lock = &lock;
    state.tones = &tones;
    state.listener = &listener;
    state.listen = &listen;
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
    audio_mixer_init(&state.mixer, &mixer_hal, &state.rtp, &state.coding);
    state.mixer.sw.control_panel = true;
    state.mixer.sw.rx_to_dac = true;
    state.mixer.sw.tx_enabled = true;
    // A-law at 8 kHz until the first frame of the radio unit tells
    audio_coding_select(&state.coding, 0);

    load_configured();
    return true;
}

void Voice::enable(const Ipv4 &peer, uint16_t peer_port, uint16_t local_port) {
    // OpenRRC counts anew with each call
    rtp_stats now = {};
    rtp_stats_snapshot(&state_->rtp, &now);
    add(state_->earlier, now);
    rtp_stats_reset(&state_->rtp);
    state_->meter.restart();
    state_->heard_rate_hz = 0;
    if (!rtp_enable(&state_->rtp, peer.data(), peer_port, peer.data(), local_port)) {
        state_->listener->log("rtp: no socket, the call has no sound");
    }
}

void Voice::disable() {
    rtp_disable(&state_->rtp);
    state_->sends_microphone.store(false, std::memory_order_relaxed);
    // The call takes its mute along, a running delay too
    const AudioGuard guard(*state_->lock);
    state_->keyed = false;
    audio_mixer_ptt_mute(&state_->mixer, false, false, 0);
}

void Voice::set_rx_timeout(uint8_t seconds) {
    rtp_set_rx_timeout(&state_->rtp, seconds);
}

bool Voice::receive(const Ipv4 &source, uint16_t source_port, std::span<const uint8_t> data, uint32_t now_ms) {
    State &state = *state_;
    state.now_ms = now_ms;
    state.heard = false;
    const uint32_t overflow = state.rtp.stats.rx_overflow;  // Written by this task only
    rtp_receive(&state.rtp, source.data(), source_port, data.data(), data.size());
    if (!state.heard) {
        return false;
    }
    if (data.size() >= RTP_DATA_OFFSET) {
        {
            const AudioGuard guard(*state.lock);
            const uint64_t bit = State::bit_of(sequence_of(data));
            state.dropped = state.rtp.stats.rx_overflow != overflow ? state.dropped | bit : state.dropped & ~bit;
        }
        state.meter.frame(sequence_of(data), timestamp_of(data), samples_of(data), now_ms);
        state.follow(data);
    }
    return true;
}

ReceiveStats Voice::take_stats() {
    ReceiveStats stats = counts();
    stats.longest_gap_ms = state_->meter.take_longest_gap_ms();
    return stats;
}

ReceiveStats Voice::counts() const {
    rtp_stats now = {};
    rtp_stats_snapshot(&state_->rtp, &now);
    ReceiveStats stats = state_->earlier;
    add(stats, now);
    stats.keep_alive_only = state_->meter.keep_alive_only();
    return stats;
}

uint32_t Voice::frames_sent() const {
    return state_->sent;
}

void Voice::send(bool call_active, uint8_t ptt_flag, bool tx_inhibit) {
    State &state = *state_;
    state.env.call_active = call_active;
    state.env.ptt_state = ptt_flag;
    state.env.tx_inhibit = tx_inhibit;
    {
        const AudioGuard guard(*state.lock);
        // Without PTT the few frames that still go out carry silence, not the microphone
        const bool open = state.settings.transmit && call_active && ptt_flag != 0;
        if (open && !state.tx_open) {
            state.from_codec.reset();  // Nothing from the last time
        }
        state.tx_open = open;
        state.sends_microphone.store(open && !tx_inhibit, std::memory_order_relaxed);
    }
    rtp_send(&state.rtp);
}

bool Voice::sends_microphone() const {
    return state_->sends_microphone.load(std::memory_order_relaxed);
}

void Voice::hold_tick() {
    rtp_hold_tick(&state_->rtp);
}

bool Voice::count_rx_timeout() {
    ::rtp &rtp = state_->rtp;
    return rtp.rx_timeout != 0 && --rtp.rx_timeout == 0;
}

void Voice::set_configured_jitter(uint8_t size, uint8_t start) {
    state_->settings.jitter_size = size;
    state_->settings.jitter_start = start;
    load_configured();
}

void Voice::configure(const ClientSettings &settings) {
    State &state = *state_;
    state.settings = settings;
    rtp_set_concealment(&state.rtp, settings.conceal);
    rtp_set_adaptive_delay(&state.rtp, settings.adaptive_delay);
    {
        const AudioGuard guard(*state.lock);
        audio_coding_select(&state.coding, 0);  // Until the first frame tells
    }
    state.received_coding = 0;
    state.received_us = 0;
    state.heard_rate_hz = 0;
    load_configured();
}

void Voice::set_speaker_volume(uint8_t step) {
    const AudioGuard guard(*state_->lock);
    state_->volume.aim(volume_gain(step));
}

void Voice::set_pc_volume(uint8_t step) {
    const AudioGuard guard(*state_->lock);
    state_->pc_volume.aim(volume_gain(step));
}

uint32_t Voice::rate_hz() const {
    return state_->heard_rate_hz;
}

void Voice::load_configured() {
    State &state = *state_;
    const ClientSettings &settings = state.settings;
    {
        const AudioGuard guard(*state.lock);
        audio_coding_set_packet_ms(&state.coding, settings.packet_ms);
    }
    state.jitter_size = settings.jitter_size;
    state.jitter_start = settings.jitter_start;
    state.apply_jitter();
}

void Voice::load_nano() {
    {
        const AudioGuard guard(*state_->lock);
        audio_coding_set_packet_ms(&state_->coding, kNanoPacketMs);
    }
    state_->apply_jitter();
}

void Voice::load_ptime(uint8_t ms) {
    if (ms < kMinPtimeMs) {
        return;
    }
    {
        const AudioGuard guard(*state_->lock);
        audio_coding_set_packet_ms(&state_->coding, ms);
    }
    state_->apply_jitter();
}

void Voice::set_jitter_depth(uint8_t depth) {
    state_->jitter_size = depth;
    state_->apply_jitter();
}

void Voice::set_jitter_start(uint8_t start) {
    state_->jitter_start = start;
    state_->apply_jitter();
}

uint8_t Voice::quality() const {
    const AudioGuard guard(*state_->lock);
    // Payload type 8, plain A-law, lies below the table and is index 0 too
    return static_cast<uint8_t>(std::max(state_->coding.coding - AUDIO_CODING_BASE, 0));
}

void Voice::speaker_mute(bool mute) {
    State &state = *state_;
    const AudioGuard guard(*state.lock);
    // PTT off told again must not start the delay again
    if (mute || state.keyed) {
        state.keyed = mute;
        state.apply_mute();
    }
}

void Voice::set_mute_options(bool full_duplex, uint16_t ptt_off_mute_ms) {
    State &state = *state_;
    const AudioGuard guard(*state.lock);
    state.settings.full_duplex = full_duplex;
    state.settings.ptt_off_mute_ms = ptt_off_mute_ms;
    // Without PTT there is only a running delay to end
    if (state.keyed || full_duplex || ptt_off_mute_ms == 0) {
        state.apply_mute();
    }
}

uint16_t Voice::ptt_hold_ms() const {
    const State &state = *state_;
    const uint32_t packet_us = state.received_us != 0 ? state.received_us : state.coding.packet_ms * 1000u;
    return static_cast<uint16_t>((packet_us * rtp_ptt_hold_packets(&state.rtp) + 999) / 1000);
}

bool Voice::block(std::span<const int16_t> microphone, std::span<int16_t> speaker, std::span<int16_t> radio,
                  std::span<int16_t> pc) {
    State &state = *state_;
    const size_t samples = std::min({microphone.size(), speaker.size(), radio.size(), pc.size()});
    bool ready = false;
    for (size_t done = 0; done + kChunk <= samples;) {
        const size_t count = std::min(samples - done, state.tone.size()) / kChunk * kChunk;
        // The sidetone has its own lock: render it before taking ours
        const bool tone = state.tones->render_tone(std::span(state.tone).first(count));
        GainRamp volume, pc_volume;
        {
            const AudioGuard guard(*state.lock);
            // OpenRRC fills a missing frame with silence, which keeps the delay, and skips it only while the queue is
            // full. A frame it dropped for that must be skipped too: silence in its place keeps the queue as full as
            // it was, so the next one is dropped, and so on. For that one the queue is called full
            const uint64_t next = State::bit_of(static_cast<uint16_t>(state.rtp.last_seq + 1));
            const uint8_t depth = state.rtp.jitter_depth;
            if ((state.dropped & next) != 0) {
                state.rtp.jitter_depth = 1;
            }
            for (size_t at = 0; at < count; at += kChunk) {
                state.convert(microphone.subspan(done + at, kChunk), speaker.subspan(done + at, kChunk));
            }
            state.rtp.jitter_depth = depth;
            std::ranges::copy(speaker.subspan(done, count), radio.begin() + done);
            volume = state.volume;  // Applied below, after the filter
            state.volume.skip(count);
            pc_volume = state.pc_volume;
            state.pc_volume.skip(count);
            ready = state.rtp.tx_ready != 0xff;
        }
        // Outside the lock, for which the engine task waits: the filter shares nothing that it guards
        state.listen->play(speaker.subspan(done, count), pc.subspan(done, count), volume);
        // Before the sidetone, which has its own level on the PC
        apply_volume(pc.subspan(done, count), pc_volume);
        // It takes the place of the call's sound, unfiltered and without the filter's delay
        for (size_t i = 0; tone && i < count; ++i) {
            state.tone[i].speaker.replace(speaker[done + i]);
            state.tone[i].pc.replace(radio[done + i]);
            state.tone[i].pc.replace(pc[done + i]);
        }
        done += count;
    }
    return ready;
}

}  // namespace rrc
