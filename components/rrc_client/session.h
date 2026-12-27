#pragma once

#include <cstdint>
#include <memory>
#include <span>

#include "client_ports.h"
#include "client_settings.h"
#include "keyer.h"

namespace rrc {

struct ClientPorts {
    Network &network;
    CatOutput &display;
    AudioLock &audio_lock;
    ToneSource &tones;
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

    // False without memory or with settings that cannot work. The ports must live as long as this object.
    bool init(const ClientSettings &settings, const ClientPorts &ports);

    void network_up(const Ipv4 &own_address, uint32_t now_ms);
    void network_down(uint32_t now_ms);
    void connect(uint32_t now_ms);
    void disconnect(uint32_t now_ms);

    void datagram(SocketKind kind, const Ipv4 &source, uint16_t source_port, std::span<const uint8_t> data,
                  uint32_t now_ms);
    void name_resolved(const Ipv4 *address, uint32_t now_ms);  // nullptr: the lookup failed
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
    bool audio_block(std::span<const int16_t> microphone, std::span<int16_t> speaker);

    ClientState state() const;
    ClientReason reason() const;
    ReceiveStats take_receive_stats();
    PttState ptt() const;
    uint32_t ptt_on_ms(uint32_t now_ms) const;  // How long PTT has been on without a break, 0 if it is off
    uint32_t frames_sent() const;               // See Voice::frames_sent()

private:
    struct State;

    std::unique_ptr<State> state_;
};

}  // namespace rrc
