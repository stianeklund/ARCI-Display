#pragma once

#include <cstdint>
#include <memory>
#include <span>

#include "client_ports.h"
#include "client_settings.h"

namespace rrc {

// The sound of a call: OpenRRC's RTP, audio coding and mixer, at 8 kHz.
// All functions are for the engine task, except block() which is for the audio task. The two tasks share the jitter
// queue, the send buffer, the coding and the mixer switches, all of it under the audio lock.
class Voice {
public:
    static constexpr uint32_t kSampleRateHz = 8000;

    Voice();
    ~Voice();
    Voice(const Voice &) = delete;
    Voice &operator=(const Voice &) = delete;

    // True for an "Audio quality" index with a coding of 8 kHz
    static bool supported_quality(int index);

    // False without memory or with a coding that is not 8 kHz. The references must live as long as this object.
    bool init(const ClientSettings &settings, Network &network, AudioLock &lock, ToneSource &tones,
              ClientListener &listener);

    void enable(const Ipv4 &peer, uint16_t peer_port, uint16_t local_port);
    void disable();
    void set_rx_timeout(uint8_t seconds);

    enum class Received { kDropped, kAccepted, kUnsupported };
    Received receive(const Ipv4 &source, uint16_t source_port, std::span<const uint8_t> data, uint32_t now_ms);

    ReceiveStats take_stats();

    // Takes over what the frames carry and sends the frame that is ready, if there is one
    void send(bool call_active, uint8_t ptt_flag, bool tx_inhibit);

    void hold_tick();  // Each 100 ms
    // Each second. True when the watchdog of the call has just run out.
    bool count_rx_timeout();

    void load_configured();
    void load_nano();  // For a peer that only does 40 ms packets of coding 0
    void load_ptime(uint8_t ms);
    void set_jitter_depth(uint8_t depth);
    void set_jitter_start(uint8_t start);
    void set_quality(int index);  // Ignored if not supported
    uint8_t quality() const;
    void speaker_mute(bool mute);
    uint16_t ptt_hold_ms() const;

    // Audio task. Takes the microphone samples, gives the speaker samples (same number) and returns true if a frame is
    // ready to send: the engine task then has to run.
    bool block(std::span<const int16_t> microphone, std::span<int16_t> speaker);

private:
    struct State;  // OpenRRC's structures, whose C headers stay in the .cpp file

    std::unique_ptr<State> state_;
};

}  // namespace rrc
