#include "antenna_choice.h"

#include <iterator>

namespace radio {
namespace {

// 9: leave the receive antenna and the drive output as they are
constexpr const char *kConnectors[] = {"AN099;AN;", "AN199;AN;"};
constexpr uint32_t kAllOfServer = (1u << kServerAntennas) - 1;

Pick pick_connector(int option, const ChoiceState &state) {
    if (option < 0 || option >= static_cast<int>(std::size(kConnectors))) return no_change(state);
    Pick result = send_commands(state, kConnectors[option]);
    result.values.antenna = option;
    result.closes = true;
    return result;
}

}  // namespace

int antenna_in_use(const ChoiceState &state) {
    const AntennaServer &server = state.antenna_server;
    if (server.in_use) return server.connected && server.active > 0 ? server.active - 1 : -1;
    return state.touch.values.antenna;
}

uint32_t antennas_not_available(const ChoiceState &state) {
    const AntennaServer &server = state.antenna_server;
    if (!server.in_use) return 0;
    return server.connected ? kAllOfServer & ~server.available : kAllOfServer;
}

Pick pick_antenna(int option, const ChoiceState &state) {
    const AntennaServer &server = state.antenna_server;
    if (!server.in_use) return pick_connector(option, state);
    if (option < 0 || option >= kServerAntennas) return no_change(state);
    if (!server.connected) return refuse(state, "NO LINK");
    Pick result = no_change(state);
    result.closes = true;
    if (option == antenna_in_use(state)) return result;
    if ((server.available >> option & 1) == 0) return refuse(state, "NOT AVAILABLE");
    result.server_antenna = option + 1;
    return result;
}

}  // namespace radio
