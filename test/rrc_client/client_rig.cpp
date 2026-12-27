#include "client_rig.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

extern "C" {
#include "audio/tone_voice.h"
}

namespace rig {
namespace {

constexpr size_t kBlock = 80;  // 10 ms, one audio block
constexpr size_t kKept = 8000;
constexpr double kPi = 3.14159265358979323846;

[[noreturn]] void fail(const char *what) {
    std::fprintf(stderr, "test rig: %s\n", what);
    std::abort();
}

void unit_send(void *context, radio_unit_socket socket, const uint8_t ip[4], uint16_t port, const uint8_t *data,
               size_t len) {
    Rig &rig = *static_cast<Rig *>(context);
    static constexpr uint16_t kPorts[] = {13000, 13001, 13002};
    if (std::memcmp(ip, kOwnAddress.data(), 4) == 0) {
        rig.to_client.send(rig.now, kPorts[socket], port, {data, len});
    }
}

Rig::Tone measure(const int16_t *samples, size_t count) {
    Rig::Tone tone;
    double sum = 0;
    size_t crossings = 0, first = 0, last = 0;
    for (size_t i = 0; i < count; ++i) {
        sum += static_cast<double>(samples[i]) * samples[i];
        if (i > 0 && samples[i - 1] < 0 && samples[i] >= 0) {
            if (crossings++ == 0) {
                first = i;
            }
            last = i;
        }
    }
    tone.rms = std::sqrt(sum / static_cast<double>(count));
    if (crossings > 1) {
        tone.hz = static_cast<double>(crossings - 1) * 8000.0 / static_cast<double>(last - first);
    }
    return tone;
}

}  // namespace

Rig::Rig(const Options &options)
    : to_unit(options.seed), to_client(options.seed * 7919 + 3), voices_(std::make_unique<tone_voices>()) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);  // What was printed is not lost with a test that hangs
    tone_voices_init(voices_.get());
    rrc::ClientSettings &settings = settings_;
    std::snprintf(settings.host.data(), settings.host.size(), "%s", options.host.c_str());
    std::snprintf(settings.password.data(), settings.password.size(), "%s", options.password.c_str());
    settings.mac = {2, 0, 0, 0, 0, 9};
    settings.transmit = options.transmit;
    if (!keyer.init({.speed_wpm = 25, .key_delay_ms = options.key_delay_ms}, *this) ||
        !session.init(settings, {*this, *this, *this, *this, *this, keyer})) {
        fail("init");
    }
    const radio_unit_io io = {this, unit_send};
    unit = radio_unit_create(kPassword, &io);
    session.ptt_contact(false, now);
}

Rig::~Rig() {
    radio_unit_destroy(unit);
}

void Rig::restart_client() {
    if (!session.init(settings_, {*this, *this, *this, *this, *this, keyer})) {
        fail("init");
    }
    session.ptt_contact(false, now);
    network_ = false;
}

void Rig::network_up() {
    network_ = true;
    session.network_up(kOwnAddress, now);
}

void Rig::network_down() {
    network_ = false;
    session.network_down(now);
}

void Rig::deliver_to_client(const sim::Packet &packet) {
    for (size_t i = 0; i < rrc::kSocketKinds; ++i) {
        if (open_[i] && ports_[i] == packet.port && network_) {
            session.datagram(static_cast<rrc::SocketKind>(i), kUnitAddress, packet.source_port, packet.data, now);
            return;
        }
    }
}

void Rig::audio() {
    samples_due_ += 8.0 * (1.0 + clock_ppm * 1e-6);
    while (samples_due_ >= kBlock) {
        samples_due_ -= kBlock;
        std::array<int16_t, kBlock> microphone{}, out{};
        for (int16_t &sample : microphone) {
            if (microphone_hz != 0) {
                microphone_phase_ += 2 * kPi * microphone_hz / 8000.0;
                sample = static_cast<int16_t>(std::sin(microphone_phase_) * microphone_amplitude);
            }
        }
        const bool ready = session.audio_block(microphone, out);
        speaker.insert(speaker.end(), out.begin(), out.end());
        if (speaker.size() > kKept) {
            speaker.erase(speaker.begin(), speaker.end() - kKept);
        }
        if (ready && !stalled_) {
            ++audio_wakes;
            session.audio_ready(now);
        }
    }
}

void Rig::step() {
    ++now;
    to_unit.deliver(now, [this](const sim::Packet &packet) {
        const radio_unit_socket socket = packet.port == 13000   ? RADIO_UNIT_SIP
                                         : packet.port == 13001 ? RADIO_UNIT_RTP
                                                                : RADIO_UNIT_RADIO;
        radio_unit_receive(unit, socket, kOwnAddress.data(), packet.source_port, packet.data.data(),
                           packet.data.size());
    });
    if (!stalled_) {
        to_client.deliver(now, [this](const sim::Packet &packet) { deliver_to_client(packet); });
        if (resolve_due_ != 0 && now >= resolve_due_) {
            resolve_due_ = 0;
            session.name_resolved(resolver_fails ? nullptr : &kUnitAddress, now);
        }
        keyer.tick(contacts, now);
        if (now % rrc::Session::kTimerMs == 0 && session.needs_timer()) {
            ++timer_calls;
            session.timer(now);
        }
    }
    audio();
    radio_unit_tick_ms(unit);
    if (lock_depth_ != 0) {
        fail("audio lock left locked");
    }
}

void Rig::run(uint32_t ms) {
    while (ms-- != 0) {
        step();
    }
}

int Rig::run_until(const std::function<bool()> &done, uint32_t limit_ms) {
    for (uint32_t i = 0; i <= limit_ms; ++i) {
        if (done()) {
            return static_cast<int>(i);
        }
        step();
    }
    return -1;
}

bool Rig::connect_and_wait() {
    if (!network_) {
        network_up();
        run(1000);
    }
    connect();
    if (run_until([this] { return in_call() && radio_unit_radio_powered(unit); }, 15000) < 0) {
        return false;
    }
    run(1500);  // The radio's start-up commands and the jitter buffers
    take_cat();
    radio_unit_take_cat(unit);
    return true;
}

void Rig::cat(std::string_view text, size_t chunk) {
    while (!text.empty()) {
        const size_t n = std::min(chunk, text.size());
        session.cat_input({reinterpret_cast<const uint8_t *>(text.data()), n}, now);
        text.remove_prefix(n);
        step();
    }
}

std::string Rig::take_cat() {
    std::string taken;
    taken.swap(display_);
    return taken;
}

void Rig::stall(uint32_t ms) {
    stalled_ = true;
    run(ms);
    stalled_ = false;
}

Rig::Tone Rig::speaker_tone(size_t samples) const {
    samples = std::min(samples, speaker.size());
    return measure(speaker.data() + speaker.size() - samples, samples);
}

Rig::Tone Rig::unit_heard(size_t samples) const {
    std::vector<int16_t> heard(samples);
    radio_unit_heard(unit, heard.data(), samples);
    return measure(heard.data(), samples);
}

bool Rig::open(rrc::SocketKind kind, uint16_t local_port, uint8_t) {
    open_[static_cast<size_t>(kind)] = true;
    ports_[static_cast<size_t>(kind)] = local_port;
    return true;
}

void Rig::close(rrc::SocketKind kind) {
    open_[static_cast<size_t>(kind)] = false;
}

bool Rig::send(rrc::SocketKind kind, const rrc::Ipv4 &address, uint16_t port, std::span<const uint8_t> data) {
    if (!network_ || !open_[static_cast<size_t>(kind)]) {
        return false;
    }
    if (address == kUnitAddress) {
        to_unit.send(now, ports_[static_cast<size_t>(kind)], port, data);
    }
    return true;
}

void Rig::resolve(const char *) {
    ++resolves;
    if (resolver_answers) {
        resolve_due_ = now + resolver_delay_ms;
    }
}

void Rig::write(std::span<const uint8_t> data) {
    display_.append(data.begin(), data.end());
}

void Rig::unlock() {
    if (--lock_depth_ < 0) {
        fail("audio lock unlocked twice");
    }
}

void Rig::render_tone(std::span<rrc::ToneSample> samples) {
    for (rrc::ToneSample &sample : samples) {
        audio_tone_mix mix = {};
        tone_voices_step(voices_.get(), &mix);
        sample = {.active = mix.local_active, .level = mix.local};
    }
}

void Rig::status(rrc::ClientState state, rrc::ClientReason reason) {
    statuses.push_back({now, state, reason});
    if (verbose) {
        std::printf("%u status %d reason %d\n", now, static_cast<int>(state), static_cast<int>(reason));
    }
}

void Rig::log(const char *text) {
    logs.emplace_back(text);
    if (verbose) {
        std::printf("%u client: %s\n", now, text);
    }
}

void Rig::tone_start(uint16_t hz, uint8_t db, uint16_t duration_ms) {
    const audio_tone_note note = {.freq_hz = hz, .level_db = db, .duration_ms = duration_ms};
    tone_voices_start(voices_.get(), TONE_SLOT_LOCAL, &note, 1);
}

void Rig::tone_release(uint16_t release_ms) {
    tone_voices_release(voices_.get(), TONE_SLOT_LOCAL, release_ms);
}

void Rig::key_event(bool down, uint32_t tick_ms, const rrc::KeyEventWire &wire) {
    key_events.emplace_back(tick_ms, down);
    session.key_event(down, wire, now);
}

}  // namespace rig
