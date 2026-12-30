#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "client_ports.h"
#include "client_settings.h"
#include "keyer.h"
#include "listen_filter.h"
#include "radio_unit.h"
#include "session.h"
#include "sim_network.h"
#include "tone_outputs.h"

struct tone_voices;

namespace rig {

inline constexpr const char *kPassword = "s3cretpw";
inline constexpr rrc::Ipv4 kOwnAddress{10, 0, 0, 9};
inline constexpr rrc::Ipv4 kUnitAddress{10, 0, 0, 2};

struct Status {
    uint32_t ms = 0;
    rrc::ClientState state{};
    rrc::ClientReason reason{};
    rrc::ClientReason last_error{};
    uint32_t coding_rate_hz = 0;
};

struct Options {
    std::string host = "10.0.0.2";
    std::string password = kPassword;
    uint32_t seed = 1;
    uint8_t key_delay_ms = 50;
    uint8_t keyer_wpm = 25;
    bool transmit = true;
    uint16_t tx_limit_s = 300;
    bool full_duplex = false;
    uint16_t ptt_off_mute_ms = 0;
    bool start_check_passed = true;  // False: as right after the start of the board
};

// The client core with everything around it, and the radio unit at the other end of a simulated network.
// All time is simulated, in steps of 1 ms.
class Rig final : public rrc::Network,
                  public rrc::CatOutput,
                  public rrc::AudioLock,
                  public rrc::ToneSource,
                  public rrc::ClientListener,
                  public rrc::KeyerOutput {
public:
    explicit Rig(const Options &options = {});
    ~Rig();
    Rig(const Rig &) = delete;
    Rig &operator=(const Rig &) = delete;

    void step();  // 1 ms
    void run(uint32_t ms);
    // Runs until `done`, returns the time it took, or -1 after `limit_ms`
    int run_until(const std::function<bool()> &done, uint32_t limit_ms);
    // Boots, connects and waits for the call and the radio
    bool connect_and_wait();

    void connect() { session.connect(now); }
    void disconnect() { session.disconnect(now); }
    void network_up();
    void network_down();
    void ptt(bool closed) { session.ptt_contact(closed, now); }
    // CAT from the display, in pieces of `chunk` bytes
    void cat(std::string_view text, size_t chunk = 1000);
    std::string take_cat();  // CAT that went to the display
    // The engine does not run for this long. The audio task and everything outside go on
    void stall(uint32_t ms);

    bool in_call() const { return session.state() == rrc::ClientState::kInCall; }
    bool unit_ptt() const { return radio_unit_ptt(unit); }
    bool unit_key() const { return radio_unit_key(unit); }
    void restart_unit() { radio_unit_restart(unit); }
    // A new radio unit in its place, with another password
    void replace_unit(const char *password);
    // Our program starts again: it knows nothing of the call, and no BYE went to the radio unit
    void restart_client();
    // The settings the session has from init, for a test that changes some and hands them to it
    rrc::ClientSettings settings() const { return settings_; }

    // The level of a tone in the latest `ms` of our speaker or of the radio's microphone input, and its frequency
    // from the zero crossings
    struct Tone {
        double rms = 0;
        double hz = 0;
    };
    Tone speaker_tone(uint32_t ms = 500) const;
    Tone unit_heard(uint32_t ms = 500) const;
    Tone radio_tone(uint32_t ms = 500) const;  // Of the sound tap
    Tone pc_tone(uint32_t ms = 500) const;     // Of what the PC records
    // The latest `ms` (at most a second) of our speaker at the codec's rate, and of the radio's microphone input at
    // the radio unit's
    std::vector<int16_t> speaker_sound(uint32_t ms) const;
    std::vector<int16_t> unit_sound(uint32_t ms) const;
    // As speaker_sound(), of the radio's sound alone, the sound tap, and of what the PC records
    std::vector<int16_t> radio_sound(uint32_t ms) const;
    std::vector<int16_t> pc_sound(uint32_t ms) const;

    // rrc::Network
    bool open(rrc::SocketKind kind, uint16_t local_port, uint8_t tos) override;
    void close(rrc::SocketKind kind) override;
    bool send(rrc::SocketKind kind, const rrc::Ipv4 &address, uint16_t port, std::span<const uint8_t> data) override;
    void resolve(const char *host) override;
    // rrc::CatOutput
    void write(std::span<const uint8_t> data) override;
    // rrc::AudioLock
    void lock() override { ++lock_depth_; }
    void unlock() override;
    // rrc::ToneSource
    void render_tone(std::span<rrc::ToneSample> samples) override;
    // rrc::ClientListener
    void status(const rrc::ConnectionStatus &status) override;
    void ptt(rrc::PttState state) override;
    void log(const char *text) override;
    // rrc::KeyerOutput
    void tone_start(uint16_t hz, uint8_t db, uint16_t duration_ms) override;
    void tone_release(uint16_t release_ms) override;
    void key_event(bool down, uint32_t tick_ms, const rrc::KeyEventWire &wire) override;

    uint32_t now = 1000;
    sim::Channel to_unit;
    sim::Channel to_client;
    rrc::Keyer keyer;
    rrc::ListenFilter listen;  // Off, as at the start of the board
    rrc::Session session;
    rrc::Contacts contacts;
    radio_unit *unit = nullptr;

    bool resolver_answers = true;
    bool resolver_fails = false;
    uint32_t resolver_delay_ms = 20;
    unsigned resolves = 0;
    std::string asked_host;  // Of the latest lookup, and of the answer to come
    unsigned audio_wakes = 0;  // Times the audio task woke the engine
    unsigned timer_calls = 0;

    int microphone_hz = 0;
    rrc::ToneOutputs sidetone;  // Told the volumes, as the firmware's sidetone is
    int microphone_amplitude = 8000;
    int clock_ppm = 0;     // Of our audio clock against the network
    bool verbose = false;  // Print the log lines of both ends

    std::vector<Status> statuses;
    std::vector<std::string> logs;
    std::vector<std::pair<uint32_t, rrc::PttState>> ptt_changes;  // As told to the listener
    std::vector<std::pair<uint32_t, bool>> key_events;  // Sent by our keyer: time, down

private:
    void deliver_to_client(const sim::Packet &packet);
    void audio();

    std::string display_;
    std::vector<int16_t> speaker_;  // At least the last second
    std::vector<int16_t> radio_;    // The same of the tap
    std::vector<int16_t> pc_;       // And of what the PC records
    rrc::ClientSettings settings_;
    std::unique_ptr<tone_voices> voices_;
    bool open_[rrc::kSocketKinds] = {};
    uint16_t ports_[rrc::kSocketKinds] = {};
    int lock_depth_ = 0;
    uint32_t resolve_due_ = 0;
    bool network_ = false;
    bool stalled_ = false;
    double samples_due_ = 0;
    double microphone_phase_ = 0;
};

}  // namespace rig
