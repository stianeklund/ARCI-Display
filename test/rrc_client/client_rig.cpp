#include "client_rig.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "board_audio_format.h"

extern "C" {
#include "audio/tone_voice.h"
}

namespace rig {
namespace {

constexpr size_t kBlock = board_audio::kBlockSamples;
constexpr uint32_t kRate = board_audio::kSampleRateHz;
constexpr size_t kKept = kRate;  // A second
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

Rig::Tone measure(const std::vector<int16_t> &sound, uint32_t rate_hz) {
    const int16_t *samples = sound.data();
    const size_t count = sound.size();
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
        tone.hz = static_cast<double>(crossings - 1) * rate_hz / static_cast<double>(last - first);
    }
    return tone;
}

}  // namespace

Rig::Rig(const Options &options)
    : to_unit(options.seed), to_client(options.seed * 7919 + 3), voices_(std::make_unique<tone_voices>()) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);  // What was printed is not lost with a test that hangs
    tone_voices_init(voices_.get());
    voices_->rate_khz = kRate / 1000;  // As the firmware's sidetone
    rrc::ClientSettings &settings = settings_;
    std::snprintf(settings.host.data(), settings.host.size(), "%s", options.host.c_str());
    std::snprintf(settings.password.data(), settings.password.size(), "%s", options.password.c_str());
    settings.mac = {2, 0, 0, 0, 0, 9};
    settings.transmit = options.transmit;
    settings.tx_limit_s = options.tx_limit_s;
    settings.full_duplex = options.full_duplex;
    settings.ptt_off_mute_ms = options.ptt_off_mute_ms;
    if (!keyer.init({.speed_wpm = options.keyer_wpm, .key_delay_ms = options.key_delay_ms}, *this) ||
        !session.init(settings, {*this, *this, *this, *this, listen, *this, keyer})) {
        fail("init");
    }
    replace_unit(kPassword);
    if (options.start_check_passed) {
        session.allow_transmit();
    }
    session.ptt_contact(false, now);
}

void Rig::replace_unit(const char *password) {
    if (unit != nullptr) {
        radio_unit_destroy(unit);
    }
    const radio_unit_io io = {this, unit_send};
    unit = radio_unit_create(password, &io);
}

Rig::~Rig() {
    radio_unit_destroy(unit);
}

void Rig::restart_client() {
    if (!session.init(settings_, {*this, *this, *this, *this, listen, *this, keyer})) {
        fail("init");
    }
    session.allow_transmit();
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
    samples_due_ += kRate / 1000 * (1.0 + clock_ppm * 1e-6);
    while (samples_due_ >= kBlock) {
        samples_due_ -= kBlock;
        std::array<int16_t, kBlock> microphone{}, out{}, radio{}, pc{};
        for (int16_t &sample : microphone) {
            if (microphone_hz != 0) {
                microphone_phase_ += 2 * kPi * microphone_hz / kRate;
                sample = static_cast<int16_t>(std::sin(microphone_phase_) * microphone_amplitude);
            }
        }
        const bool ready = session.audio_block(microphone, out, radio, pc);
        speaker_.insert(speaker_.end(), out.begin(), out.end());
        radio_.insert(radio_.end(), radio.begin(), radio.end());
        pc_.insert(pc_.end(), pc.begin(), pc.end());
        if (speaker_.size() >= 2 * kKept) {  // Not each block: that would move a second of sound each time
            speaker_.erase(speaker_.begin(), speaker_.end() - kKept);
            radio_.erase(radio_.begin(), radio_.end() - kKept);
            pc_.erase(pc_.begin(), pc_.end() - kKept);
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
            session.name_resolved(asked_host, resolver_fails ? nullptr : &kUnitAddress, now);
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

std::vector<int16_t> Rig::speaker_sound(uint32_t ms) const {
    const size_t samples = std::min({size_t{ms} * kRate / 1000, speaker_.size(), kKept});
    return {speaker_.end() - static_cast<ptrdiff_t>(samples), speaker_.end()};
}

std::vector<int16_t> Rig::radio_sound(uint32_t ms) const {
    const size_t samples = std::min({size_t{ms} * kRate / 1000, radio_.size(), kKept});
    return {radio_.end() - static_cast<ptrdiff_t>(samples), radio_.end()};
}

std::vector<int16_t> Rig::pc_sound(uint32_t ms) const {
    const size_t samples = std::min({size_t{ms} * kRate / 1000, pc_.size(), kKept});
    return {pc_.end() - static_cast<ptrdiff_t>(samples), pc_.end()};
}

std::vector<int16_t> Rig::unit_sound(uint32_t ms) const {
    std::vector<int16_t> sound(std::min<size_t>(size_t{ms} * radio_unit_rate_hz(unit) / 1000, RADIO_UNIT_HEARD_MAX));
    radio_unit_heard(unit, sound.data(), sound.size());
    return sound;
}

Rig::Tone Rig::speaker_tone(uint32_t ms) const {
    return measure(speaker_sound(ms), kRate);
}

Rig::Tone Rig::radio_tone(uint32_t ms) const {
    return measure(radio_sound(ms), kRate);
}

Rig::Tone Rig::pc_tone(uint32_t ms) const {
    return measure(pc_sound(ms), kRate);
}

Rig::Tone Rig::unit_heard(uint32_t ms) const {
    return measure(unit_sound(ms), radio_unit_rate_hz(unit));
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

// As the firmware's Resolver: one lookup at a time, and the answer says for which host it is
void Rig::resolve(const char *host) {
    if (resolve_due_ != 0) {
        return;
    }
    ++resolves;
    asked_host = host;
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

bool Rig::render_tone(std::span<rrc::ToneSample> samples) {
    for (rrc::ToneSample &sample : samples) {
        audio_tone_mix mix = {};
        tone_voices_step(voices_.get(), &mix);
        sample = sidetone.next(mix.local_active, mix.local);
    }
    return true;
}

void Rig::status(const rrc::ConnectionStatus &status) {
    statuses.push_back({now, status.state, status.reason, status.last_error, status.coding_rate_hz});
    if (verbose) {
        std::printf("%u status %d reason %d\n", now, static_cast<int>(status.state), static_cast<int>(status.reason));
    }
}

void Rig::ptt(rrc::PttState state) {
    ptt_changes.emplace_back(now, state);
    if (verbose) {
        std::printf("%u ptt %s\n", now, rrc::to_text(state));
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
