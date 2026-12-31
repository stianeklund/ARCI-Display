#pragma once

#include <cstdint>
#include <memory>
#include <span>
#include <string_view>

#include "client_ports.h"
#include "client_settings.h"
#include "keyer.h"
#include "listen_filter.h"
#include "settings_model.h"

namespace rrc {

struct ClientPorts {
    Network &network;
    CatOutput &display;
    AudioLock &audio_lock;
    ToneSource &tones;
    ListenFilter &listen;  // Of the speaker's and the PC's sound. Set by whoever likes, run by audio_block()
    ClientListener &listener;
    Keyer &keyer;
};

// The OpenRRC client of one radio unit, as program mode 20 control unit.
//
// One task calls it for each thing that happens; nothing in here waits or loops on a clock. `now_ms` is a free
// running millisecond clock. Beside the events the task calls timer() every kTimerMs, and that is the only wake-up
// the client asks for. audio_block() alone belongs to the audio task.
class Session {
public:
    static constexpr uint32_t kTimerMs = 100;

    Session();
    ~Session();
    Session(const Session &) = delete;
    Session &operator=(const Session &) = delete;

    // False without memory or with settings that cannot work. The ports must live as long as this object. Without a
    // host there is no radio unit yet: connect() then does nothing until configure() gives one.
    bool init(const ClientSettings &settings, const ClientPorts &ports);
    // True while no connection is wanted or up
    bool configurable() const;
    // The settings for the connection from now on, another radio unit perhaps. False, and nothing changed, unless
    // configurable(), or without memory.
    bool configure(const ClientSettings &settings, uint32_t now_ms);
    // The time limit holds at once, also in a call. The jitter buffer holds from the next call
    void set_call_options(uint16_t tx_limit_s, JitterPackets jitter, uint32_t now_ms);
    void set_speaker_volume(uint8_t step);  // 0 (off) to 20, in steps of 2.5 dB
    void set_pc_volume(uint8_t step);       // The radio's sound to the PC, in the same steps
    // The speaker while we transmit and after it. Holds at once, also in a call
    void set_speaker_mute(bool full_duplex, uint16_t ptt_off_mute_ms);

    // The start check has passed (StartCheck). Until then, after init(), the PTT contact is not taken, TX; is dropped
    // and no key event goes out
    void allow_transmit();

    void network_up(const Ipv4 &own_address, uint32_t now_ms);
    void network_down(uint32_t now_ms);
    void connect(uint32_t now_ms);
    void disconnect(uint32_t now_ms);

    void datagram(SocketKind kind, const Ipv4 &source, uint16_t source_port, std::span<const uint8_t> data,
                  uint32_t now_ms);
    // nullptr: the lookup failed. An answer for another host than the one set is dropped, and asked again
    void name_resolved(std::string_view host, const Ipv4 *address, uint32_t now_ms);
    void cat_input(std::span<const uint8_t> data, uint32_t now_ms);
    // The debounced PTT contact, at each change and once at the start
    void ptt_contact(bool closed, uint32_t now_ms);
    // From KeyerOutput::key_event, so also from inside calls of this class
    bool key_event(bool down, const KeyEventWire &wire, uint32_t now_ms);
    void audio_ready(uint32_t now_ms);  // audio_block() returned true
    void timer(uint32_t now_ms);
    // Whether timer() is to be called: while a connection is wanted or still ending. Changes only in the calls above
    bool needs_timer() const;

    // Audio task, see Voice::block()
    bool audio_block(std::span<const int16_t> microphone, std::span<int16_t> speaker, std::span<int16_t> radio,
                     std::span<int16_t> pc);
    bool sends_microphone() const;  // From any task, see Voice::sends_microphone()

    ClientState state() const;
    ClientReason reason() const;
    ConnectionStatus status() const;
    ReceiveStats take_receive_stats();
    ReceiveStats receive_counts() const;        // See Voice::counts()
    PttState ptt() const;
    uint32_t ptt_on_ms(uint32_t now_ms) const;  // How long PTT has been on without a break, 0 if it is off
    uint32_t frames_sent() const;               // See Voice::frames_sent()

private:
    struct State;

    std::unique_ptr<State> state_;
};

}  // namespace rrc
