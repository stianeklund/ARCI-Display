#pragma once

#include <cstdint>
#include <memory>
#include <span>

#include "client_ports.h"
#include "client_settings.h"
#include "listen_filter.h"

namespace rrc {

// The sound of a call: OpenRRC's RTP, audio coding and mixer, which run at the rate of the coding (8, 12, 16 or
// 24 kHz), and the converters between that rate and the codec's.
// The radio unit chooses the coding with its own "Audio quality" setting; it does not ask the caller. So the coding of
// its frames is the coding in force, for what is sent as well.
// All functions are for the engine task, except block() which is for the audio task. The two tasks share the jitter
// queue, the send buffer, the coding and the mixer switches, all of it under the audio lock.
class Voice {
public:
    Voice();
    ~Voice();
    Voice(const Voice &) = delete;
    Voice &operator=(const Voice &) = delete;

    // False without memory. The references must live as long as this object.
    bool init(const ClientSettings &settings, Network &network, AudioLock &lock, ToneSource &tones,
              ClientListener &listener, ListenFilter &listen);

    void enable(const Ipv4 &peer, uint16_t peer_port, uint16_t local_port);
    void disable();
    void set_rx_timeout(uint8_t seconds);

    // True if it is a frame of the radio unit
    bool receive(const Ipv4 &source, uint16_t source_port, std::span<const uint8_t> data, uint32_t now_ms);

    ReceiveStats take_stats();
    ReceiveStats counts() const;  // take_stats() without the longest gap, which it leaves to be taken
    uint32_t frames_sent() const;  // Audio frames handed to the network, keep-alives too, over all calls

    // Takes over what the frames carry and sends the frame that is ready, if there is one
    void send(bool call_active, uint8_t ptt_flag, bool tx_inhibit);
    // Whether the frames carry the microphone, as of the latest send(). From any task
    bool sends_microphone() const;

    void hold_tick();  // Each 100 ms
    // Each second. True when the watchdog of the call has just run out.
    bool count_rx_timeout();

    // The jitter buffer of ClientSettings, and loads it
    void set_configured_jitter(uint8_t size, uint8_t start);
    // Another radio unit: as after init(), with these settings. No call may be up
    void configure(const ClientSettings &settings);
    void set_speaker_volume(uint8_t step);  // 0 (off) to kVolumeSteps, the radio's sound only
    void set_pc_volume(uint8_t step);       // The same for what a PC records
    uint32_t rate_hz() const;               // Of the latest audio frame of this call, 0 before the first
    void load_configured();
    void load_nano();  // For a peer that only does 40 ms packets of coding 0
    void load_ptime(uint8_t ms);
    void set_jitter_depth(uint8_t depth);
    void set_jitter_start(uint8_t start);
    uint8_t quality() const;  // "Audio quality" index of the coding in force
    // Mutes while the radio control has PTT on, and for the mute delay after it
    void speaker_mute(bool mute);
    // Holds at once, also with PTT on and in the mute delay. Full duplex never mutes. A mute delay of 0 ends a running
    // one; another delay holds from the next PTT off
    void set_mute_options(bool full_duplex, uint16_t ptt_off_mute_ms);
    uint16_t ptt_hold_ms() const;

    // Audio task. Takes the microphone samples, gives the speaker samples (same number), both at the codec's rate in
    // blocks of its size, and returns true if a frame is ready to send: the engine task then has to run. The sidetone
    // is put in at the codec's rate, past the converter and its delay.
    // `radio` gets the radio's sound alone, before the speaker volume and the listening filter: for the sound tap. `pc`
    // gets what a PC records: the same, or through the listening filter where that is set, at the PC's volume.
    bool block(std::span<const int16_t> microphone, std::span<int16_t> speaker, std::span<int16_t> radio,
               std::span<int16_t> pc);

private:
    struct State;  // OpenRRC's structures, whose C headers stay in the .cpp file

    std::unique_ptr<State> state_;
};

}  // namespace rrc
