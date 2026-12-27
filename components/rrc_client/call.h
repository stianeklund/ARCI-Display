#pragma once

#include <cstdint>
#include <memory>
#include <span>

#include "client_ports.h"
#include "client_settings.h"

namespace rrc {

class RadioLink;
class Voice;

// OpenRRC's sip_state
enum class CallState : uint8_t {
    kIdle = 0,
    kCalling = 1,
    kInCall = 2,
    kRinging = 3,
    kRegistering = 4,
    kError = 6,
};

// The call to the radio unit: OpenRRC's SIP session, as app_sip.c drives it. It never waits: the address of the
// radio unit is given from outside before a call.
class Call {
public:
    Call();
    ~Call();
    Call(const Call &) = delete;
    Call &operator=(const Call &) = delete;

    // False without memory. The references must live as long as this object.
    bool init(const ClientSettings &settings, Network &network, Voice &voice, RadioLink &radio,
              ClientListener &listener);

    void command(int sip_command, const char *argument);  // OpenRRC's enum sip_command
    void hang_up();                                       // Also cancels a call that is not answered yet
    CallState state() const;
    void set_state(int sip_state);

    void receive(const Ipv4 &source, uint16_t source_port, std::span<const uint8_t> data);

    void set_own_address(const Ipv4 &address);
    void set_peer_address(const Ipv4 &address);
    void forget_peer_address();  // A dotted host is never forgotten
    bool address_known() const;
    const Ipv4 &peer_address() const;

    void poll_tick();    // Each 100 ms
    void second_tick();  // Each second
    void rtp_timeout();

    // Why the call that just ended, or did not come up, did so
    ClientReason end_reason(bool was_in_call) const;

private:
    struct State;  // OpenRRC's session, whose C headers stay in the .cpp file

    std::unique_ptr<State> state_;
};

}  // namespace rrc
