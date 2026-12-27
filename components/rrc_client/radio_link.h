#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>

#include "client_ports.h"
#include "client_settings.h"
#include "keyer.h"

namespace rrc {

class Call;
class Voice;

// The radio control channel and the CAT link: OpenRRC's radioctrl and program mode 20 as a control unit.
//
// Mode 20 calls the radio unit when the device on its CAT port says PS; and hangs up when it says PS0;. Here the
// user's connect and disconnect speak for that device: the unit's own PS; poll is answered while a connection is
// wanted and never reaches the display.
class RadioLink {
public:
    static constexpr uint8_t kPeerModeUnknown = 0xff;

    RadioLink();
    ~RadioLink();
    RadioLink(const RadioLink &) = delete;
    RadioLink &operator=(const RadioLink &) = delete;

    // False without memory. The references must live as long as this object.
    bool init(const ClientSettings &settings, Network &network, CatOutput &display, Call &call, Voice &voice,
              ClientListener &listener);

    // CAT bytes of the display. Returns how many were taken, poll() makes room
    size_t cat_push(std::span<const uint8_t> data);
    // Handles every whole CAT message that is waiting
    void poll();

    // Queues PS1; or PS0; as if the display had sent it, and answers the unit's own PS; from now on, or not
    void set_connect_wanted(bool wanted);
    // A new call: if the display had the sound muted with RRM1;, the radio unit is asked for it again
    void restore_mute();
    void forget_mute();

    // True once after the display itself sent PS0; while a connection was wanted
    bool take_switched_off();

    void set_ptt(bool closed);
    void report_ptt();  // Tells the radio unit at once instead of at the next 100 ms
    uint8_t ptt_flag() const;

    void set_network_up(bool up);
    void set_env(bool call_inhibit, uint16_t ptt_delay_ms);
    void tick_1ms();
    void tick_10ms();
    void periodic();  // Each 100 ms
    void tick_1s();
    void open();  // Each second: opens the socket once the network is up
    void update_outputs();

    void udp_receive(const Ipv4 &source, uint16_t source_port, std::span<const uint8_t> data);
    void send_key_event(const KeyEventWire &wire);

    void set_peer(const Ipv4 &address);
    void set_data_port(uint16_t port);
    void sip_data(const char *body);
    void peer_announce(bool nano, uint8_t peer_mode);
    void set_negotiated_quality(uint8_t quality);
    void call_ended();
    void note_sip_error();

private:
    struct State;  // OpenRRC's radio control, whose C headers stay in the .cpp file

    std::unique_ptr<State> state_;
};

}  // namespace rrc
